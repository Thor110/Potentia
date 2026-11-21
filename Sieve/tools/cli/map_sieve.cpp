#include "cli/map_sieve.hpp"

#include "cli/args.hpp"
#include "cli/items.hpp"
#include "cli/pack.hpp"
#include "sieve/paths.hpp"

#include <fstream>
#include <iterator>
#include <random>
#include <vector>
#include <algorithm>
#include <thread>
#include <set>
#include <mutex>
#include <map>
#include <stdexcept>

namespace sieve::cli {

namespace fs = std::filesystem;

Map map_of_instructions(const Manifest& m, const std::string& name)
{
    // Each file's bytes, cut from the contents as installing cuts them.
    std::vector<std::pair<const ManifestEntry*, std::vector<uint8_t>>> files;
    size_t at = 0;
    for (const ManifestEntry& e : m.entries)
    {
        if (e.dir) continue;
        if (!m.with_contents || m.contents.size() - at < e.size) throw std::runtime_error("the instructions end before " + e.path);
        files.emplace_back(&e, std::vector<uint8_t>(m.contents.begin() + std::ptrdiff_t(at), m.contents.begin() + std::ptrdiff_t(at + e.size)));
        at += size_t(e.size);
    }
    if (m.graph.empty())
    {
        // Instructions without a graph part: a map of the tree they carry, every file named by its
        // own SHA-256 (the listing may leave it out, the tree's covering it).
        Manifest named = m;
        size_t k = 0;
        for (ManifestEntry& e : named.entries)
            if (!e.dir) e.sha256 = sha256_hex(files[k++].second);
        return map_of_manifest(named, name);
    }
    Map map = Map::parse(m.graph, false);
    for (MapNode& node : map.nodes)
    {
        if (node.kind != MapNode::Held) continue;
        bool found = false;
        for (auto& [e, bytes] : files)
            if (e->path == node.path)
            {
                if (bytes.size() != node.size || sha256_hex(bytes) != node.sha256)
                    throw std::runtime_error("map: " + node.path + "'s bytes do not match its SHA-256");
                node.bytes = bytes;
                found = true;
                break;
            }
        if (!found) throw std::runtime_error("map: the instructions do not carry " + node.path);
    }
    return map;
}

bool is_old_map_file(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    char head[11] = {};
    in.read(head, sizeof head);
    return in.gcount() == 11 && std::string(head, 11) == "sieve-map-v";
}

Map read_map_file(const fs::path& file, bool* is_map)
{
    if (is_old_map_file(file))
    {
        if (is_map) *is_map = true;
        std::ifstream in(file, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), {});
        return Map::parse(bytes);
    }
    const Manifest m = installable_manifest(file, false);
    if (is_map) *is_map = !m.graph.empty();
    const std::u8string stem = file.stem().u8string();
    return map_of_instructions(m, std::string(stem.begin(), stem.end()));
}

namespace {

struct MapMemo
{
    std::mutex m;
    struct Kept
    {
        uint64_t size = 0;
        fs::file_time_type when{};
        Map map;
        bool is_map = false;
    };
    std::map<std::string, Kept> kept;
};
MapMemo& map_memo()
{
    static MapMemo memo;
    return memo;
}

// The prefetching threads, joined before the program ends (declared after the memory, so they are
// joined first as statics are destroyed).
struct Prefetches
{
    std::mutex m;
    std::set<std::string> started;
    std::vector<std::thread> threads;
    ~Prefetches()
    {
        for (auto& t : threads)
            if (t.joinable()) t.join();
    }
};
Prefetches& prefetches()
{
    (void)map_memo(); // (made first, so destroyed after the threads are joined)
    static Prefetches p;
    return p;
}

} // namespace

Map read_map_file_cached(const fs::path& file, bool* is_map)
{
    std::error_code ec;
    const uint64_t size = fs::file_size(file, ec);
    const fs::file_time_type when = fs::last_write_time(file, ec);
    const std::string key = sieve::u8(fs::absolute(file, ec)); // (UTF-8: the narrow string can throw on Windows)
    MapMemo& memo = map_memo();
    {
        std::lock_guard<std::mutex> lock(memo.m);
        if (const auto it = memo.kept.find(key); it != memo.kept.end() && it->second.size == size && it->second.when == when)
        {
            if (is_map) *is_map = it->second.is_map;
            return it->second.map;
        }
    }
    bool im = false;
    Map read = read_map_file(file, &im); // (outside the lock: a large map decodes while others are asked for)
    {
        std::lock_guard<std::mutex> lock(memo.m);
        memo.kept[key] = {size, when, read, im};
    }
    if (is_map) *is_map = im;
    return read;
}

void prefetch_maps(const fs::path& folder)
{
    Prefetches& p = prefetches();
    std::lock_guard<std::mutex> lock(p.m);
    std::error_code ec;
    if (!p.started.insert(sieve::u8(fs::absolute(folder, ec))).second) return;
    try
    {
        p.threads.emplace_back([folder] {
            std::error_code e2;
            std::vector<fs::path> files;
            for (const auto& e : fs::directory_iterator(folder, e2))
                if (e.is_regular_file() && (e.path().extension() == ".sieve" || e.path().extension() == ".map")) files.push_back(e.path());
            std::sort(files.begin(), files.end());
            for (const auto& f : files)
                try
                {
                    (void)read_map_file_cached(f);
                }
                catch (const std::exception&)
                {
                    // (said by whoever reads it, when it is read)
                }
        });
    }
    catch (const std::system_error&)
    {
        // no thread to be had: each map is read when it is first needed, as before
    }
}

void write_map_instructions(const Map& map, const fs::path& out, double search_per_file)
{
    struct Forget // (whatever happens, the copy kept in memory is not the file any more: dropped)
    {
        const fs::path& f;
        ~Forget()
        {
            // (keyed as read_map_file_cached keys it; a destructor must not throw, so a failure
            // here leaves the copy in memory, which is checked by size and time when next read)
            try
            {
                std::error_code ec;
                const std::string key = sieve::u8(fs::absolute(f, ec));
                std::lock_guard<std::mutex> lock(map_memo().m);
                map_memo().kept.erase(key);
            }
            catch (...)
            {
            }
        }
    } forget{out};
    // The held files, laid out as a folder named as the map's root, then packed as that folder's
    // instructions are; the map's text is their graph part.
    std::random_device rd;
    const fs::path work = fs::temp_directory_path() / ("sieve-map-" + std::to_string(rd()) + std::to_string(rd()));
    const fs::path dir = work / fs::path(std::u8string(map.root.begin(), map.root.end()));
    struct Cleanup
    {
        fs::path p;
        ~Cleanup()
        {
            std::error_code ec;
            fs::remove_all(p, ec);
        }
    } cleanup{work};
    fs::create_directories(dir);
    for (const MapNode& n : map.nodes)
    {
        if (n.kind != MapNode::Held) continue;
        std::ofstream f(dir / fs::path(std::u8string(n.path.begin(), n.path.end())), std::ios::binary);
        f.write(reinterpret_cast<const char*>(n.bytes.data()), std::streamsize(n.bytes.size()));
        f.close(); // (checked once closed: a small file is written as it closes)
        if (!f) throw std::runtime_error("cannot stage " + n.path + " for the map");
    }
    Manifest m = walk_folder(dir);
    m.graph = map.text(); // before packing: the listing packed is the one with the graph part
    // The newest version (its listing in bytes holds the graph part's lines as they are), compressed
    // formats optimised but only made again exactly (temporary): a held archive is carried as what it
    // holds where that is smaller and Sieve gives it back byte for byte, its SHA-256 the map's.
    const bool temporary = compressed_temporary(), permanent = compressed_permanent();
    set_compressed_modes(true, false);
    try
    {
        add_packed_newest(m, dir, nullptr, search_per_file, true);
    }
    catch (...)
    {
        set_compressed_modes(temporary, permanent);
        throw;
    }
    set_compressed_modes(temporary, permanent);
    write_raw_address_file(out, raw_of_file(m.file()), false);
}

} // namespace sieve::cli
