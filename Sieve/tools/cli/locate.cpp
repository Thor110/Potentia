// The file locator and the manifest creator (locate.hpp).

#include "cli/locate.hpp"
#include "cli/case_names.hpp"
#include "cli/delta.hpp" // v32: a file as its differences from another
#include "cli/text_spans.hpp" // v33 draft: binary a text writes out carried decoded
#include "cli/pack.hpp" // pack_threads, memory_free: files decoded at once

#include <functional>
#include <iterator>
#include "cli/vault.hpp"

#include "sieve/hex.hpp"
#include "sieve/rope_wave.hpp"
#include "sieve/mix.hpp"
#include "sieve/sha256.hpp"
#include "sieve/varint.hpp"

#include "Bra.h"
#include "Lzma2Dec.h"

#include <algorithm>
#include <system_error>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace sieve::cli {

namespace fs = std::filesystem;

namespace {

// ---- v4: the two streams unpacked, and each file's way followed

void* lzma_alloc(ISzAllocPtr, size_t size) { return size ? std::malloc(size) : nullptr; }
void lzma_free(ISzAllocPtr, void* address) { std::free(address); }
const ISzAlloc kLzmaAlloc = {lzma_alloc, lzma_free};

// An LZMA2 dictionary size as its property byte: the smallest p whose size, (2 | (p & 1)) <<
// (p / 2 + 11), holds it (40: 4 GiB less one byte).
uint8_t lzma2_property(uint32_t dictionary)
{
    for (uint8_t p = 0; p < 40; ++p)
        if (uint64_t(dictionary) <= (uint64_t(2 | (p & 1)) << (p / 2 + 11))) return p;
    return 40;
}

thread_local uint64_t g_decode_limit = 0; // DecodeLimit's: 0, none

// Refuses a size the instructions declare that is past this thread's DecodeLimit.
void within_decode_limit(uint64_t bytes, const char* what)
{
    if (g_decode_limit && bytes > g_decode_limit)
        throw std::runtime_error(std::string("these Sieve instructions declare ") + what + " of " + std::to_string(bytes) + " bytes, more than the " +
                                 std::to_string(g_decode_limit) + " allowed here");
}

// Memory that can be had for installing, or 0 where it cannot be known: on Linux the kernel's
// MemAvailable (free memory and the cache it can give back; memory_free counts only the free, which
// on a busy machine can be a small part of it), elsewhere memory_free.
uint64_t memory_available_now()
{
#if defined(__linux__)
    if (std::ifstream mi("/proc/meminfo"); mi)
        for (std::string line; std::getline(mi, line);)
            if (line.rfind("MemAvailable:", 0) == 0)
            {
                const unsigned long long kb = std::strtoull(line.c_str() + 13, nullptr, 10);
                if (kb) return uint64_t(kb) << 10;
            }
#endif
    return memory_free();
}

// What a raw LZMA2 stream makes, from its chunks' headers alone (each says how many bytes it makes):
// the size is read before anything that size is made, so a stream cannot claim gigabytes it does not
// hold (4 November 2026: a 30 KB file declaring 6 GB had the reader make 6 GB of zeros before the
// decoder found it short). Control byte 0 ends it; 1 and 2 are a stored chunk (2 bytes: size - 1);
// 0x80 and over an LZMA chunk (its size's top 5 bits in the control byte, then 2 bytes: size - 1;
// 2 bytes: packed size - 1; then a properties byte where the control byte is 0xC0 or over). Anything
// else, or a chunk running past the end, is no LZMA2 stream: nullopt.
static std::optional<uint64_t> lzma2_made(std::span<const uint8_t> packed)
{
    uint64_t made = 0;
    size_t at = 0;
    while (at < packed.size())
    {
        const uint8_t c = packed[at];
        if (c == 0) return at + 1 == packed.size() ? std::optional<uint64_t>(made) : std::nullopt;
        if (c == 1 || c == 2)
        {
            if (packed.size() - at < 3) return std::nullopt;
            const uint64_t n = ((uint64_t(packed[at + 1]) << 8) | packed[at + 2]) + 1;
            if (packed.size() - at - 3 < n) return std::nullopt;
            made += n;
            at += 3 + size_t(n);
            continue;
        }
        if (c < 0x80) return std::nullopt;
        const size_t head = c >= 0xC0 ? 6 : 5;
        if (packed.size() - at < head) return std::nullopt;
        const uint64_t n = ((uint64_t(c & 0x1F) << 16) | (uint64_t(packed[at + 1]) << 8) | packed[at + 2]) + 1;
        const uint64_t p = ((uint64_t(packed[at + 3]) << 8) | packed[at + 4]) + 1;
        if (packed.size() - at - head < p) return std::nullopt;
        made += n;
        at += head + size_t(p);
    }
    return made; // (no end marker: the decoder judges that)
}

// unpack_stream's streams that are not mixed: carried as they are, or LZMA2 (their size checked).
static std::vector<uint8_t> unpack_stream_plain(std::span<const uint8_t> packed, const PackedStream& s, bool x86)
{
    if (s.dictionary != 0)
        if (const std::optional<uint64_t> made = lzma2_made(packed); !made || *made != s.bytes)
            throw std::runtime_error("the installer's packed files are damaged (a stream's chunks do not make the size it declares)");
    std::vector<uint8_t> out(size_t(s.bytes));
    if (s.dictionary == 0)
    {
        // v12: carried as it is (only the lzma2 stream; the reader checks that).
        if (x86 || packed.size() != out.size()) throw std::runtime_error("the installer's packed files are damaged");
        std::copy(packed.begin(), packed.end(), out.begin());
        return out;
    }
    SizeT out_len = out.size(), in_len = packed.size();
    ELzmaStatus status;
    const SRes r = Lzma2Decode(out.data(), &out_len, packed.data(), &in_len, lzma2_property(s.dictionary), LZMA_FINISH_END, &status, &kLzmaAlloc);
    if (r != SZ_OK || out_len != out.size() || in_len != packed.size()) throw std::runtime_error("the installer's packed files are damaged");
    if (x86)
    {
        UInt32 state = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
        z7_BranchConvSt_X86_Dec(out.data(), out.size(), 0, &state);
    }
    return out;
}

// One stream: raw LZMA2 of `bytes` bytes, then (x86) the x86 branch filter undone, as 7-Zip's BCJ
// and xz's x86 filter both define it, from position 0.
std::vector<uint8_t> unpack_stream(std::span<const uint8_t> packed, const PackedStream& s, bool x86)
{
    within_decode_limit(s.bytes, "a stream");
    // What the packed bytes can make at most, checked before anything that size is made (a damaged or
    // hostile file must not claim gigabytes in a few bytes): carried as it is, its own size; LZMA2, 2
    // MiB for every 6 packed bytes (a chunk of LZMA data is at least 6 bytes, its control byte, its
    // sizes and one of data, and makes at most 2 MiB); mixing, as mix4_file bounds it.
    const uint64_t most = !s.mixed.empty() ? ~uint64_t(0) : s.dictionary == 0 ? uint64_t(packed.size()) : (uint64_t(packed.size()) / 6 + 1) * (uint64_t(2) << 20);
    if (s.bytes > most) throw std::runtime_error("the installer's packed files are damaged (a stream larger than its packed bytes can make)");
    if (s.bytes == 0)
    {
        if (!packed.empty() && !(packed.size() == 1 && packed[0] == 0)) throw std::runtime_error("the installer's packed files are damaged");
        return {};
    }
    if (s.mixed.empty()) return unpack_stream_plain(packed, s, x86);
    // v29: mixed by mix-v4 (only the lzma2 stream; the reader checks that), with the word list where
    // its parameters name one. (Nothing is made before mixing makes it.)
    try
    {
        const Mix4Params p = Mix4Params::parse(s.mixed);
        if (p.width) throw std::invalid_argument("a picture's parameters for a stream");
        const MixDictionary* words = nullptr;
        if (p.dictionary)
        {
            if (!mix_words())
                throw std::runtime_error("these Sieve instructions carry their files mixed with a word list: open them with Sieve (sieve install, or the hallway's File Locator), which has it");
            words = &mix_words()(p.list());
        }
        if (x86) throw std::invalid_argument("the x86 stream mixed");
        return mix4_file(packed, p, words, s.bytes);
    }
    catch (const std::invalid_argument& e)
    {
        throw std::runtime_error(std::string("the installer's packed files are damaged (") + e.what() + ")");
    }
}

// A text's lines: its bytes split at each line feed (n line feeds make n + 1 lines).
std::vector<std::span<const uint8_t>> lines_of(const std::vector<uint8_t>& t)
{
    std::vector<std::span<const uint8_t>> out;
    size_t at = 0;
    for (size_t i = 0; i < t.size(); ++i)
        if (t[i] == '\n')
        {
            out.emplace_back(t.data() + at, i - at);
            at = i + 1;
        }
    out.emplace_back(t.data() + at, t.size() - at);
    return out;
}

// Every file's bytes from a v4 manifest's streams, in manifest order.
ItemMaker& item_maker()
{
    static ItemMaker f;
    return f;
}

Remaker& remaker()
{
    static Remaker f;
    return f;
}

namespace {

// A file whose decoding waits, so that such files are decoded at once (the rope's and mixing's: each
// on its own, its code a part of the rope stream). Its memory: roughly what decoding it holds.
struct Deferred
{
    size_t i = 0;
    std::string path;
    std::function<std::vector<uint8_t>()> decode;
    uint64_t memory = 0;
    std::vector<uint8_t>* out = nullptr; // v30: a group's bytes, cut into its files after (else bytes[i])
};

// Every deferred file decoded into bytes[i], on up to pack_threads() threads at once, with no more
// begun while those under way hold half the memory free (2 GB where that cannot be known); one at a
// time at the least. The bytes are the same at any thread count (each file is decoded alone); a
// failure is reported as the first file's in order, as one at a time reports it.
void decode_deferred(const std::vector<Deferred>& jobs, std::vector<std::vector<uint8_t>>& bytes)
{
    if (jobs.empty()) return;
    const uint64_t free = memory_free(), budget = free ? free / 2 : (uint64_t(2) << 30);
    // A file whose decoding needs more memory than is free is refused before any is decoded: its
    // size is the instructions' word, and a few bytes of code can claim gigabytes (made at that
    // size first, refused only when the code runs out); a real one that large would not fit either.
    if (free)
        for (const Deferred& d : jobs)
            if (d.memory > free)
                throw std::runtime_error(d.path + " needs " + std::to_string(d.memory >> 20) + " MiB of memory to be decoded, more than the " +
                                         std::to_string(free >> 20) + " MiB free");
    const unsigned threads = unsigned(std::min<size_t>(std::max(1u, pack_threads()), jobs.size()));
    std::vector<std::exception_ptr> failed(jobs.size());
    std::mutex mx;
    std::condition_variable cv;
    size_t next = 0;
    uint64_t in_use = 0;
    auto work = [&] {
        for (;;)
        {
            size_t j = 0;
            {
                std::unique_lock<std::mutex> lock(mx);
                if (next >= jobs.size()) return;
                j = next++;
                cv.wait(lock, [&] { return in_use == 0 || in_use + jobs[j].memory <= budget; });
                in_use += jobs[j].memory;
            }
            try
            {
                (jobs[j].out ? *jobs[j].out : bytes[jobs[j].i]) = jobs[j].decode();
            }
            catch (...)
            {
                failed[j] = std::current_exception();
            }
            {
                std::lock_guard<std::mutex> lock(mx);
                in_use -= jobs[j].memory;
            }
            cv.notify_all();
        }
    };
    std::vector<std::thread> pool;
    for (unsigned t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (auto& t : pool) t.join();
    for (size_t j = 0; j < jobs.size(); ++j)
        if (failed[j])
            try
            {
                std::rethrow_exception(failed[j]);
            }
            catch (const std::invalid_argument& x)
            {
                throw std::runtime_error("manifest: " + jobs[j].path + ": " + x.what());
            }
}

} // namespace

} // namespace

static bool decimal(std::string_view t) { return !t.empty() && t.size() <= 19 && t.find_first_not_of("0123456789") == std::string_view::npos && (t.size() == 1 || t[0] != '0'); }

// A listing's number, refused as the manifest's own fault where it is not one Sieve writes (a bare
// std::stoull would let "-1" through as 2^64 - 1, and fail on 20 digits with only "stoull").
static uint64_t listed_number(std::string_view t, const char* what)
{
    if (!decimal(t)) throw std::runtime_error(std::string("manifest: ") + what + " is not a number as Sieve writes one: " + std::string(t.substr(0, 40)));
    return std::stoull(std::string(t));
}

// For each of `owners` (paths), the indices in 0..n of the paths under it ("<owner>/..."), in that
// order: each path's folders walked once against the set, so a listing of many archives or texts is
// not scanned once for each of them (review 6, P5; the oracle walks them the same way).
template <class PathOf>
static std::unordered_map<std::string, std::vector<size_t>> under_each(const std::unordered_set<std::string>& owners, size_t n, PathOf path_of)
{
    std::unordered_map<std::string, std::vector<size_t>> under;
    if (owners.empty()) return under;
    for (size_t k = 0; k < n; ++k)
    {
        const std::string& p = path_of(k);
        for (size_t slash = p.find('/'); slash != std::string::npos; slash = p.find('/', slash + 1))
            if (const auto it = owners.find(p.substr(0, slash)); it != owners.end()) under[*it].push_back(k);
    }
    return under;
}

// Whether any folder of `p` (a path before one of its slashes) is in `tops`.
static bool under_any(const std::string& p, const std::unordered_set<std::string>& tops)
{
    if (tops.empty()) return false;
    for (size_t slash = p.find('/'); slash != std::string::npos; slash = p.find('/', slash + 1))
        if (tops.count(p.substr(0, slash))) return true;
    return false;
}

namespace {

// The length before each code in the rope stream (sieve/varint.hpp), at `ra`; never past its end.
uint64_t rope_length(const Manifest& m, size_t& ra, const std::string& path)
{
    uint64_t len = 0;
    if (sieve::read_varint(std::span<const uint8_t>(m.rope_carried.data(), m.rope_carried.size()), ra, len, 9) != sieve::VarintFault::none)
        throw std::runtime_error("the installer's rope stream ends before " + path + " or is not written as Sieve writes it");
    return len;
}

std::vector<uint8_t> unpack_v4(Manifest& m)
{
    {
        // Every file's bytes as declared, and what each archive made again is made from, before any
        // of them is made (an item's size is what it is made, from a place no longer than its line's).
        uint64_t declared = 0;
        auto add = [&](uint64_t n) { declared = n > UINT64_MAX - declared ? UINT64_MAX : declared + n; };
        for (const ManifestEntry& e : m.entries)
        {
            if (e.dir) continue;
            if (e.size != kSizeAsMade) add(e.size);
            if (e.remake.empty()) continue;
            const std::string inner = e.remake.substr(e.remake.rfind(' ') + 1);
            if (!inner.empty() && inner.size() <= 19 && inner.find_first_not_of("0123456789") == std::string::npos) add(std::stoull(inner));
        }
        within_decode_limit(declared, "files");
        // Every file is held in memory until all are checked, and at the peak each is held twice (as
        // made, and in the folder's bytes), so a total past half the memory available is refused
        // before any is made (4 November 2026: 171 bytes of runs declaring a 3 GB file were installed
        // with 5.7 GB in use; a real folder that large would not fit either). Where what is available
        // cannot be known, nothing is refused here.
        if (const uint64_t free = memory_available_now(); free && declared > free / 2)
            throw std::runtime_error("these Sieve instructions make " + std::to_string(declared >> 20) + " MiB of files, and making them takes about twice that in memory: more than the " +
                                     std::to_string(free >> 20) + " MiB available");
    }
    if (m.x86.packed > m.streams.size() || m.streams.size() - m.x86.packed != m.lzma2.packed) throw std::runtime_error("manifest: its streams are not the size its lines say");
    const std::span<const uint8_t> all(m.streams);
    if (!m.lzma2.mixed.empty() && !m.v32 && Mix4Params::parse(m.lzma2.mixed).by_use)
        throw std::runtime_error("manifest: its lzma2 stream mixed with a word list counted by use (F80), which is sieve-manifest-v32's");
    if (!m.lzma2.mixed.empty() && Mix4Params::parse(m.lzma2.mixed).instructions)
        throw std::runtime_error("manifest: its lzma2 stream mixed with the x86 instruction model (E1), which is for a program alone");
    if (!m.lzma2.mixed.empty() && !m.v33 && match_ways(Mix4Params::parse(m.lzma2.mixed)))
        throw std::runtime_error("manifest: its lzma2 stream mixed with the match model's ways (R1, M4, C2), the x86 filter (X), the palette (P) or a primer (W), which are sieve-manifest-v33's");
    // The two streams from their own bytes. Where the lzma2 stream is mixed (as slow to decode as
    // to code) and the x86 stream holds programs, the x86 stream is decoded on a thread of its own
    // meanwhile, so its time is no longer added to the mixing's.
    std::vector<uint8_t> x86, plain;
    // v34: the x86 filter restarted at each program (SPECIFICATIONS §12.2 v34): the stream decoded
    // without it here, and each program's own bytes unfiltered from their own start as it is taken.
    const bool x86_each = m.v34;
    if (!m.lzma2.mixed.empty() && m.x86.packed > 0 && pack_threads() > 1)
    {
        std::exception_ptr fault;
        std::thread beside([&] {
            try
            {
                x86 = unpack_stream(all.subspan(0, size_t(m.x86.packed)), m.x86, !x86_each);
            }
            catch (...)
            {
                fault = std::current_exception();
            }
        });
        try
        {
            plain = unpack_stream(all.subspan(size_t(m.x86.packed)), m.lzma2, false);
        }
        catch (...)
        {
            beside.join();
            throw;
        }
        beside.join();
        if (fault) std::rethrow_exception(fault);
    }
    else
    {
        x86 = unpack_stream(all.subspan(0, size_t(m.x86.packed)), m.x86, !x86_each);
        plain = unpack_stream(all.subspan(size_t(m.x86.packed)), m.lzma2, false);
    }
    std::vector<ManifestEntry*> files;
    for (ManifestEntry& e : m.entries)
        if (!e.dir) files.push_back(&e);
    std::vector<std::vector<uint8_t>> bytes(files.size());
    std::vector<std::pair<size_t, std::vector<uint8_t>>> masks(files.size()); // derived: its base, its mask
    std::vector<std::pair<size_t, std::vector<uint8_t>>> deltas(files.size()); // v32: its base, its script
    std::vector<char> is_delta(files.size(), 0);
    std::vector<int64_t> copy_from(files.size(), -1); // v33 draft: a copy's first
    size_t xa = 0, pa = 0, ra = 0;
    std::vector<Deferred> deferred; // the rope's and mixing's files, decoded at once after the listing is read
    std::vector<char> late(files.size(), 0); // files whose bytes come after the listing is read (remade after, too)
    // A file made again from a recipe (an archive, a JPEG from its brunsli form, a PNG), as a job for
    // decode_deferred's pool: from its own bytes alone, so the files are made on every core at once
    // (3 November 2026: they were made one at a time). A recipe's fault is said as before, without
    // the pool's "manifest:" before it.
    auto remake_job = [](size_t i, const ManifestEntry& e, std::vector<uint8_t> in) {
        auto own = std::make_shared<const std::vector<uint8_t>>(std::move(in));
        const std::string recipe = e.remake;
        // Its bytes in and out, and what its compressor takes to work, whatever the file's size (4
        // November 2026 review: xz at -9 takes about 674 MiB, so a dozen small .xz files remade on
        // every core at once could ask for gigabytes the budget never saw): xz, lzma and lzip about
        // 700 MiB; zstd and brotli at their strongest a few hundred; the rest a few MiB.
        const std::string kind = recipe.substr(0, recipe.find(' '));
        const uint64_t working = kind == "xz" || kind == "lzma" || kind == "lz" ? uint64_t(700) << 20
                                 : kind == "zst" || kind == "br"                 ? uint64_t(400) << 20
                                                                                 : uint64_t(16) << 20;
        const uint64_t memory = 2 * (uint64_t(own->size()) + e.size) + working;
        return Deferred{i, e.path,
                        [own, recipe] {
                            try
                            {
                                return remaker()(recipe, *own);
                            }
                            catch (const std::invalid_argument& x)
                            {
                                throw std::runtime_error(x.what());
                            }
                        },
                        memory};
    };
    std::vector<size_t> remade; // (in the listing's order)
    auto remade_as_listed = [&](const std::vector<size_t>& which) {
        for (const size_t i : which)
            if (bytes[i].size() != files[i]->size)
                throw std::runtime_error(files[i]->path + " was not remade as it was (" + std::to_string(bytes[i].size()) + " bytes, not " +
                                         std::to_string(files[i]->size) + "): this Sieve's compressor writes differently from the one that made the instructions");
    };
    // v30: groups of files mixed together, each decoded as one ("mixt <parameters> T<bytes>" opens
    // one, its code next in the rope stream; "mixn" is the next of the open group's files), then cut.
    struct Group
    {
        std::vector<uint8_t> bytes;
        uint64_t total = 0, used = 0;
        std::string first; // its first file, to name it
    };
    std::vector<std::unique_ptr<Group>> groups;
    struct Slice
    {
        size_t i, group;
        uint64_t at, size;
    };
    std::vector<Slice> slices;
    auto group_done = [&](const char* where) {
        if (!groups.empty() && groups.back()->used != groups.back()->total)
            throw std::runtime_error("manifest: the group of files mixed together from " + groups.back()->first + " ends " + where +
                                     " before its files have its bytes");
    };
    auto take = [](const std::vector<uint8_t>& from, size_t& at, uint64_t n, const std::string& path) {
        if (from.size() - at < n) throw std::runtime_error("the installer ends before " + path);
        std::vector<uint8_t> out(from.begin() + std::ptrdiff_t(at), from.begin() + std::ptrdiff_t(at + n));
        at += size_t(n);
        return out;
    };
    // First what is carried as it is, and each mask; then each derived file, from its base.
    std::vector<size_t> base_lines(files.size(), 0);
    for (size_t i = 0; i < files.size(); ++i)
    {
        // v14: a file remade from what it holds is that first (its inner size), then remade below.
        ManifestEntry e = *files[i];
        if (!e.remake.empty())
        {
            const std::string inner = e.remake.substr(e.remake.rfind(' ') + 1);
            if (inner.empty() || inner.size() > 19 || inner.find_first_not_of("0123456789") != std::string::npos ||
                (e.way != "raw" && e.way.rfind("rope ", 0) != 0 && e.way.rfind("pieces ", 0) != 0 && e.way.rfind("mix ", 0) != 0 && e.way.rfind("mix2 ", 0) != 0 && e.way.rfind("mix3 ", 0) != 0 && e.way.rfind("mix4 ", 0) != 0 && e.way.rfind("mixt ", 0) != 0 && e.way != "mixn" && e.way != "runs"))
                throw std::runtime_error("manifest: " + e.path + " is remade from what no way gives");
            e.size = std::stoull(inner);
        }
        if (e.way == "x86")
        {
            bytes[i] = take(x86, xa, e.size, e.path);
            if (x86_each)
            {
                UInt32 state = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
                z7_BranchConvSt_X86_Dec(bytes[i].data(), bytes[i].size(), 0, &state);
            }
        }
        else if (e.way == "raw") bytes[i] = take(plain, pa, e.size, e.path);
        else if (m.items && e.way.rfind("item ", 0) == 0)
        {
            // An item of one of Sieve's lines: made again from its line and its place there.
            const std::string rest = e.way.substr(5);
            const size_t sp = rest.find(' ');
            const size_t k = sp == std::string::npos ? m.lines.size() : size_t(listed_number(rest.substr(0, sp), "an item's line"));
            if (k >= m.lines.size()) throw std::runtime_error("manifest: " + e.path + " names a line it does not list");
            if (!item_maker())
                throw std::runtime_error("these Sieve instructions carry items of Sieve's lines (" + e.path +
                                         "): open them with Sieve (sieve install, or the hallway's File Locator), which makes them again");
            bytes[i] = item_maker()(m.lines[k], rest.substr(sp + 1));
        }
        else if (m.pieces && m.roped && e.way.rfind("pieces ", 0) == 0)
        {
            // v13: "pieces z17733 r4121949 rope <parameters>": its z pieces next in the lzma2 stream,
            // its r pieces joined and coded by the rope, next in the rope stream; laid out in order.
            const std::string w = e.way.substr(7);
            const size_t rp_at = w.find(" rope ");
            if (rp_at == std::string::npos) throw std::runtime_error("manifest: " + e.path + "'s pieces name no rope");
            std::vector<std::pair<char, uint64_t>> list;
            uint64_t zsum = 0, rsum = 0;
            for (size_t a = 0; a < rp_at;)
            {
                size_t sp = w.find(' ', a);
                if (sp == std::string::npos || sp > rp_at) sp = rp_at;
                const std::string t = w.substr(a, sp - a);
                if (t.size() < 2 || (t[0] != 'z' && t[0] != 'r') || t.find_first_not_of("0123456789", 1) != std::string::npos || t[1] == '0' ||
                    t.size() > 17 || (!list.empty() && list.back().first == t[0]))
                    throw std::runtime_error("manifest: " + e.path + "'s pieces are not written as Sieve writes them");
                const uint64_t n = std::stoull(t.substr(1));
                // (Never more than the file has left: the sum checked below could otherwise wrap round.)
                if (n > e.size - std::min(e.size, zsum + rsum)) throw std::runtime_error("manifest: " + e.path + "'s pieces are not its size");
                list.emplace_back(t[0], n);
                (t[0] == 'z' ? zsum : rsum) += n;
                a = sp + 1;
            }
            if (list.size() < 2 || zsum + rsum != e.size) throw std::runtime_error("manifest: " + e.path + "'s pieces are not its size");
            const std::vector<uint8_t> z = take(plain, pa, zsum, e.path);
            const uint64_t len = rope_length(m, ra, e.path);
            if (m.rope_carried.size() - ra < len) throw std::runtime_error("the installer's rope stream ends before " + e.path);
            std::vector<uint8_t> rbytes;
            try
            {
                const RopeParams prp = RopeParams::parse(w.substr(rp_at + 6));
                if (prp.above && !m.rope_above)
                    throw std::invalid_argument("a rope-wave-v5 way (the byte above) in " + std::string(m.version()) + ", which has none");
                if (rope_v6(prp) && !m.v23)
                    throw std::invalid_argument("a rope-wave-v6 way (the triangle) in " + std::string(m.version()) + ", which has none");
                rbytes = rope_file(std::span<const uint8_t>(m.rope_carried.data() + ra, size_t(len)), prp, rsum);
            }
            catch (const std::invalid_argument& x)
            {
                throw std::runtime_error("manifest: " + e.path + ": " + x.what());
            }
            ra += size_t(len);
            bytes[i].reserve(size_t(e.size));
            size_t za = 0, rb = 0;
            for (const auto& [k, n] : list)
            {
                const std::vector<uint8_t>& from = k == 'z' ? z : rbytes;
                size_t& at = k == 'z' ? za : rb;
                bytes[i].insert(bytes[i].end(), from.begin() + std::ptrdiff_t(at), from.begin() + std::ptrdiff_t(at + n));
                at += size_t(n);
            }
        }
        else if (m.roped && e.way.rfind("rope ", 0) == 0)
        {
            // v8: made again from its code, next in the rope stream (a varint of its length first).
            const uint64_t len = rope_length(m, ra, e.path);
            if (m.rope_carried.size() - ra < len) throw std::runtime_error("the installer's rope stream ends before " + e.path);
            try
            {
                const RopeParams rp = RopeParams::parse(e.way.substr(5));
                if (rp.columns && !m.rope_columns)
                    throw std::invalid_argument("a rope-wave-v2 way (columns) in " + std::string(kRopeManifestVersion) + ", which has none");
                if (rp.columns == 2 && !m.rope_lines)
                    throw std::invalid_argument("a rope-wave-v3 way (columns by line) in " + std::string(m.version()) + ", which has none");
                if (rp.grouped && !m.rope_groups)
                    throw std::invalid_argument("a rope-wave-v4 way (columns sharing tables) in " + std::string(m.version()) + ", which has none");
                if (rp.above && !m.rope_above)
                    throw std::invalid_argument("a rope-wave-v5 way (the byte above) in " + std::string(m.version()) + ", which has none");
                if (rope_v6(rp) && !m.v23)
                    throw std::invalid_argument("a rope-wave-v6 way (the triangle) in " + std::string(m.version()) + ", which has none");
                const std::span<const uint8_t> code(m.rope_carried.data() + ra, size_t(len));
                const uint64_t size = e.size;
                deferred.push_back({i, e.path, [code, rp, size] { return rope_file(code, rp, size); }, size * 24 + code.size()});
            }
            catch (const std::invalid_argument& x)
            {
                throw std::runtime_error("manifest: " + e.path + ": " + x.what());
            }
            ra += size_t(len);
        }
        else if (m.roped && m.v30 && e.way.rfind("mixt ", 0) == 0)
        {
            // v30: a group's first file: the group's parameters and size, its code next in the rope stream.
            group_done("at another group");
            const std::string w = e.way.substr(5);
            const size_t t = w.rfind(" T");
            if (t == std::string::npos || w.find_first_not_of("0123456789", t + 2) != std::string::npos || t + 2 >= w.size() || w.size() - t - 2 > 19)
                throw std::runtime_error("manifest: " + e.path + "'s group is not written as Sieve writes it");
            const uint64_t total = std::stoull(w.substr(t + 2));
            if (std::to_string(total) != w.substr(t + 2)) throw std::runtime_error("manifest: " + e.path + "'s group is not written as Sieve writes it");
            const uint64_t len = rope_length(m, ra, e.path);
            if (m.rope_carried.size() - ra < len) throw std::runtime_error("the installer's rope stream ends before " + e.path);
            try
            {
                const Mix4Params mp = Mix4Params::parse(w.substr(0, t));
                if (mp.width) throw std::invalid_argument("a picture's parameters for a group of files");
                if (match_ways(mp) && !m.v33) throw std::invalid_argument("the match model's ways (R1, M4, C2), the x86 filter (X), the palette (P) and a primer (W) are sieve-manifest-v33's");
                if (mp.instructions && !m.v34) throw std::invalid_argument("the x86 instruction model (E1) is sieve-manifest-v34's");
                const MixDictionary* words = nullptr;
                if (mp.dictionary)
                {
                    if (!mix_words())
                        throw std::runtime_error("these Sieve instructions carry files mixed with a word list (" + e.path +
                                                 "): open them with Sieve (sieve install, or the hallway's File Locator), which has it");
                    if (mp.by_use && !m.v32) throw std::invalid_argument("a word list counted by use (F80) is sieve-manifest-v32's");
                    words = &mix_words()(mp.list());
                }
                groups.push_back(std::make_unique<Group>());
                groups.back()->total = total;
                groups.back()->first = e.path;
                const std::span<const uint8_t> code(m.rope_carried.data() + ra, size_t(len));
                const uint64_t memory = (uint64_t(16) << mp.table_bits) * 4 + (uint64_t(16) << 20) * mp.candidates + total; // (C2: a second match table)
                deferred.push_back({i, e.path, [code, mp, words, total] { return mix4_file(code, mp, words, total); }, memory, &groups.back()->bytes});
            }
            catch (const std::invalid_argument& x)
            {
                throw std::runtime_error("manifest: " + e.path + ": " + x.what());
            }
            ra += size_t(len);
            if (groups.back()->total - groups.back()->used < e.size) throw std::runtime_error("manifest: " + e.path + " is larger than its group");
            slices.push_back({i, groups.size() - 1, groups.back()->used, e.size});
            groups.back()->used += e.size;
            late[i] = 1;
        }
        else if (m.v30 && e.way == "mixn")
        {
            // v30: the next of the open group's files.
            if (groups.empty() || groups.back()->total - groups.back()->used < e.size)
                throw std::runtime_error("manifest: " + e.path + " is in a group of files mixed together that is not open, or is too small for it");
            slices.push_back({i, groups.size() - 1, groups.back()->used, e.size});
            groups.back()->used += e.size;
            late[i] = 1;
        }
        else if (m.roped && ((m.v24 && e.way.rfind("mix ", 0) == 0) || (m.v26 && e.way.rfind("mix2 ", 0) == 0) || (m.v27 && e.way.rfind("mix3 ", 0) == 0) || (m.v28 && e.way.rfind("mix4 ", 0) == 0)))
        {
            // v24: made again by mixing, from its code, next in the rope stream (a varint of its length first).
            // v26: "mix2 B22" (mix-v2), or a picture's "mix2 B22 I949x1", the same way.
            const uint64_t len = rope_length(m, ra, e.path);
            if (m.rope_carried.size() - ra < len) throw std::runtime_error("the installer's rope stream ends before " + e.path);
            try
            {
                const std::span<const uint8_t> code(m.rope_carried.data() + ra, size_t(len));
                const uint64_t size = e.size;
                if (e.way.rfind("mix4 ", 0) == 0)
                {
                    // v28: mix-v4 (a word list where its parameters name one, made ready here, once).
                    const Mix4Params mp = Mix4Params::parse(e.way.substr(5));
                    if (match_ways(mp) && !m.v33) throw std::invalid_argument("the match model's ways (R1, M4, C2), the x86 filter (X), the palette (P) and a primer (W) are sieve-manifest-v33's");
                if (mp.instructions && !m.v34) throw std::invalid_argument("the x86 instruction model (E1) is sieve-manifest-v34's");
                    const MixDictionary* words = nullptr;
                    if (mp.dictionary)
                    {
                        if (!mix_words())
                            throw std::runtime_error("these Sieve instructions carry a file mixed with a word list (" + e.path +
                                                     "): open them with Sieve (sieve install, or the hallway's File Locator), which has it");
                        if (mp.by_use && !m.v32) throw std::invalid_argument("a word list counted by use (F80) is sieve-manifest-v32's");
                        words = &mix_words()(mp.list());
                    }
                    const uint64_t memory = (uint64_t(16) << mp.table_bits) * 4 + (uint64_t(16) << 20) * mp.candidates + size; // (C2: a second match table)
                    deferred.push_back({i, e.path, [code, mp, words, size] { return mix4_file(code, mp, words, size); }, memory});
                }
                else if (e.way.rfind("mix3 ", 0) == 0)
                {
                    // v27: mix-v3, with a word list (made ready here, once, before the files are decoded at once).
                    const Mix3Params mp = Mix3Params::parse(e.way.substr(5));
                    if (!mix_words())
                        throw std::runtime_error("these Sieve instructions carry a file mixed with a word list (" + e.path +
                                                 "): open them with Sieve (sieve install, or the hallway's File Locator), which has it");
                    const MixDictionary* words = &mix_words()(mp.dictionary);
                    const uint64_t memory = (uint64_t(16) << mp.table_bits) * 4 + (uint64_t(16) << 20) + (uint64_t(9) << 20) + size;
                    deferred.push_back({i, e.path, [code, mp, words, size] { return mix3_file(code, mp, *words, size); }, memory});
                }
                else if (e.way.rfind("mix2 ", 0) == 0)
                {
                    const Mix2Params mp = Mix2Params::parse(e.way.substr(5));
                    // (15 tables of 2^B counters of 4 bytes, the match's table, the SSE stages, the file)
                    const uint64_t memory = (uint64_t(15) << mp.table_bits) * 4 + (uint64_t(16) << 20) + (uint64_t(9) << 20) + size;
                    deferred.push_back({i, e.path, [code, mp, size] { return mix2_file(code, mp, size); }, memory});
                }
                else
                {
                    const MixParams mp = MixParams::parse(e.way.substr(4));
                    deferred.push_back({i, e.path, [code, mp, size] { return mix_file(code, mp, size); }, (uint64_t(8) << mp.table_bits) * 4 + size});
                }
            }
            catch (const std::invalid_argument& x)
            {
                throw std::runtime_error("manifest: " + e.path + ": " + x.what());
            }
            ra += size_t(len);
        }
        else if (m.roped && e.way == "runs")
        {
            // v33 draft: a repeating byte or pattern, its code next in the rope stream (a varint of its
            // length first): each segment its count (a varint, 1 or more), its pattern's length (a
            // varint, 1 or more) and its pattern's bytes, repeated count times; the segments making
            // the file's size and the code read to its end.
            if (!m.v33) throw std::runtime_error("manifest: " + e.path + " is carried as a repeating byte or pattern, which is sieve-manifest-v33's");
            const uint64_t len = rope_length(m, ra, e.path);
            if (m.rope_carried.size() - ra < len) throw std::runtime_error("the installer's rope stream ends before " + e.path);
            const uint8_t* c = m.rope_carried.data() + ra;
            const size_t end = size_t(len);
            ra += end;
            auto varint = [&](size_t& at) {
                uint64_t v = 0;
                if (const sieve::VarintFault f = sieve::read_varint(std::span<const uint8_t>(c, end), at, v); f != sieve::VarintFault::none)
                    throw std::runtime_error("manifest: " + e.path + "'s segments end part way or are not written as Sieve writes them");
                return v;
            };
            std::vector<uint8_t> out;
            out.reserve(size_t(e.size));
            for (size_t at = 0; at < end;)
            {
                const uint64_t count = varint(at), length = varint(at);
                if (count != 0 && length == 0)
                {
                    // A ramp: a byte for its values' width and order (0 to 3 for 1, 2, 4 or 8
                    // bytes, plus 4 for big-endian; one byte has no order), then its first value
                    // and its step (not 0), each of that width, little-endian; count values, each
                    // the one before plus the step, wrapping.
                    if (at >= end || c[at] > 7 || c[at] == 4) throw std::runtime_error("manifest: " + e.path + "'s segments are not written as Sieve writes them");
                    const size_t w = size_t(1) << (c[at] & 3);
                    const bool big = (c[at] & 4) != 0;
                    ++at;
                    if (end - at < 2 * w) throw std::runtime_error("manifest: " + e.path + "'s segments end part way");
                    uint64_t value = 0, step = 0;
                    for (size_t k = 0; k < w; ++k) value |= uint64_t(c[at + k]) << (8 * k), step |= uint64_t(c[at + w + k]) << (8 * k);
                    at += 2 * w;
                    const uint64_t mask = w == 8 ? ~uint64_t(0) : (uint64_t(1) << (8 * w)) - 1;
                    if (step == 0) throw std::runtime_error("manifest: " + e.path + "'s segments are not written as Sieve writes them");
                    if (count > (e.size - out.size()) / w) throw std::runtime_error("manifest: " + e.path + "'s segments do not make its size");
                    for (uint64_t k = 0; k < count; ++k)
                    {
                        for (size_t j = 0; j < w; ++j) out.push_back(uint8_t(value >> (8 * (big ? w - 1 - j : j))));
                        value = (value + step) & mask;
                    }
                    continue;
                }
                if (count == 0 || length == 0 || length > end - at) throw std::runtime_error("manifest: " + e.path + "'s segments are not written as Sieve writes them");
                const uint64_t room = e.size - out.size();
                if (length > room || count > room / length) throw std::runtime_error("manifest: " + e.path + "'s segments do not make its size");
                for (uint64_t k = 0; k < count; ++k) out.insert(out.end(), c + at, c + at + length);
                at += size_t(length);
            }
            if (out.size() != e.size) throw std::runtime_error("manifest: " + e.path + "'s segments do not make its size");
            bytes[i] = std::move(out);
        }
        else if (m.v32 && e.way.rfind("delta ", 0) == 0)
        {
            // v32: "delta <K> <L>": its L-byte script next in the lzma2 stream, applied below.
            const std::string w = e.way.substr(6);
            const size_t sp = w.find(' ');
            const std::string k = w.substr(0, sp), l = sp == std::string::npos ? std::string() : w.substr(sp + 1);
            if (!decimal(k) || !decimal(l) || !e.remake.empty()) throw std::runtime_error("manifest: " + e.path + "'s delta is not written as Sieve writes it");
            deltas[i] = {size_t(std::stoull(k)), take(plain, pa, std::stoull(l), e.path)};
            is_delta[i] = 1;
        }
        else if (e.way.rfind("copy ", 0) == 0)
        {
            // v33 draft: "copy <K>": the same bytes as file K (not itself a copy), filled in once every
            // other file is made, below.
            if (!m.v33) throw std::runtime_error("manifest: " + e.path + " is carried as a copy of another, which is sieve-manifest-v33's");
            const std::string k = e.way.substr(5);
            if (!decimal(k) || !e.remake.empty() || e.member) throw std::runtime_error("manifest: " + e.path + "'s copy is not written as Sieve writes it");
            copy_from[i] = int64_t(std::stoull(k));
        }
        else if (e.way.rfind("lines ", 0) != 0) throw std::runtime_error("manifest: " + e.path + " has no way to be carried (its way: \"" + e.way + "\")");
        if (!deferred.empty() && deferred.back().i == i) late[i] = 1;
        if (!e.remake.empty() && !late[i] && e.remake.rfind("skm ", 0) != 0 && e.remake.rfind("spn ", 0) != 0) // (a file whose bytes come later, once they have; v31's and v33's, below)
        {
            if (!remaker())
                throw std::runtime_error("these Sieve instructions remake an archive from what it holds (" + e.path +
                                         "): open them with Sieve (sieve install, or the hallway's File Locator), which remakes it");
            // (Made with the deferred files, on every core: each from its own bytes alone. It was one
            // at a time here; checked below in the listing's order.)
            deferred.push_back(remake_job(i, e, std::move(bytes[i])));
            remade.push_back(i);
        }
    }
    if (ra != m.rope_carried.size()) throw std::runtime_error("manifest: its rope stream holds more than its files");
    // The deferred files decoded, at once; then those remade from them, in order.
    group_done("with the listing");
    decode_deferred(deferred, bytes);
    remade_as_listed(remade);
    // v30: each group cut into its files.
    for (const Slice& c : slices)
    {
        const std::vector<uint8_t>& g = groups[c.group]->bytes;
        bytes[c.i].assign(g.begin() + std::ptrdiff_t(c.at), g.begin() + std::ptrdiff_t(c.at + c.size));
    }
    groups.clear();
    // Those whose own bytes were decoded above, made again from them, on every core as well.
    std::vector<Deferred> late_remakes;
    std::vector<size_t> late_remade;
    for (size_t d = 0; d < files.size(); ++d)
    {
        if (!late[d]) continue;
        const ManifestEntry& e = *files[d];
        if (e.remake.empty() || e.remake.rfind("skm ", 0) == 0 || e.remake.rfind("spn ", 0) == 0) continue;
        if (!remaker())
            throw std::runtime_error("these Sieve instructions remake an archive from what it holds (" + e.path +
                                     "): open them with Sieve (sieve install, or the hallway's File Locator), which remakes it");
        late_remakes.push_back(remake_job(d, e, std::move(bytes[d])));
        late_remade.push_back(d);
    }
    decode_deferred(late_remakes, bytes);
    remade_as_listed(late_remade);
    for (size_t i = 0; i < files.size(); ++i)
    {
        const ManifestEntry& e = *files[i];
        if (e.way.rfind("lines ", 0) != 0) continue;
        const size_t k = size_t(listed_number(e.way.substr(6), "a mask's file"));
        if (k >= files.size() || (files[k]->way != "x86" && files[k]->way != "raw" && files[k]->way.rfind("item ", 0) != 0 &&
                                  files[k]->way.rfind("rope ", 0) != 0 && files[k]->way.rfind("pieces ", 0) != 0 && files[k]->way.rfind("mix ", 0) != 0 && files[k]->way.rfind("mix2 ", 0) != 0 && files[k]->way.rfind("mix3 ", 0) != 0 && files[k]->way.rfind("mix4 ", 0) != 0 && files[k]->way.rfind("mixt ", 0) != 0 &&
                                  files[k]->way != "mixn" && files[k]->way != "runs"))
            throw std::runtime_error("manifest: " + e.path + " is derived from a file that is not carried");
        const auto lines = lines_of(bytes[k]);
        masks[i] = {k, take(plain, pa, (lines.size() + 7) / 8, e.path)};
    }
    if (xa != x86.size() || pa != plain.size()) throw std::runtime_error("manifest: its streams hold more than its files");
    std::vector<uint8_t>().swap(x86); // (done with: every file's bytes are taken from them)
    std::vector<uint8_t>().swap(plain);
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (files[i]->way.rfind("lines ", 0) != 0) continue;
        const auto lines = lines_of(bytes[masks[i].first]);
        const std::vector<uint8_t>& mask = masks[i].second;
        bool first = true;
        for (size_t l = 0; l < lines.size(); ++l)
            if (mask[l / 8] >> (l % 8) & 1)
            {
                if (!first) bytes[i].push_back('\n');
                bytes[i].insert(bytes[i].end(), lines[l].begin(), lines[l].end());
                first = false;
            }
    }
    // Each archive's and each text's members, by its path, in the listing's order.
    std::unordered_set<std::string> owners;
    for (const ManifestEntry* f : files)
        if (f->remake.rfind("skm ", 0) == 0 || f->remake.rfind("spn ", 0) == 0) owners.insert(f->path);
    const std::unordered_map<std::string, std::vector<size_t>> members_under = under_each(owners, files.size(), [&](size_t k) -> const std::string& { return files[k]->path; });
    static const std::vector<size_t> no_members;
    auto members_of_owner = [&](const std::string& path) -> const std::vector<size_t>& {
        const auto it = members_under.find(path);
        return it == members_under.end() ? no_members : it->second;
    };
    // v31: each archive made again from its skeleton (its own bytes) and its members' bytes after,
    // in the listing's order, which is the archive's; the members stay (not installed).
    for (size_t d = 0; d < files.size(); ++d)
    {
        const ManifestEntry& e = *files[d];
        if (e.remake.rfind("skm ", 0) != 0) continue;
        if (!remaker())
            throw std::runtime_error("these Sieve instructions remake an archive from what it holds (" + e.path +
                                     "): open them with Sieve (sieve install, or the hallway's File Locator), which remakes it");
        std::vector<uint8_t> whole = bytes[d];
        for (const size_t k : members_of_owner(e.path))
            if (files[k]->member) whole.insert(whole.end(), bytes[k].begin(), bytes[k].end());
        const std::string skeleton = e.remake.substr(e.remake.rfind(' ') + 1);
        bytes[d] = remaker()("sk " + skeleton + " " + std::to_string(whole.size()), whole);
        if (bytes[d].size() != e.size)
            throw std::runtime_error(e.path + " was not remade as it was (" + std::to_string(bytes[d].size()) + " bytes, not " + std::to_string(e.size) +
                                     "): this Sieve's compressor writes differently from the one that made the instructions");
    }
    // v33 draft: each text with the binary it writes out carried decoded made again from its skeleton (its own
    // bytes) and its members, in the listing's order (spans-v1); the members stay (not installed).
    for (size_t d = 0; d < files.size(); ++d)
    {
        const ManifestEntry& e = *files[d];
        if (e.remake.rfind("spn ", 0) != 0) continue;
        std::vector<std::span<const uint8_t>> parts;
        for (const size_t k : members_of_owner(e.path))
            if (files[k]->member) parts.emplace_back(bytes[k]);
        try
        {
            if (spans::members_of(bytes[d]) != parts.size()) throw std::runtime_error("spans-v1: the skeleton does not count its members");
            bytes[d] = spans::made_from(bytes[d], parts, e.size);
        }
        catch (const std::runtime_error& x)
        {
            throw std::runtime_error("manifest: " + e.path + ": " + x.what());
        }
        if (bytes[d].size() != e.size) throw std::runtime_error(e.path + " was not made again as it was (" + std::to_string(bytes[d].size()) + " bytes, not " + std::to_string(e.size) + ")");
    }
    // v32: each file carried as its differences from another, made from that file as installed (not
    // itself a delta), and its script let go.
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (!is_delta[i]) continue;
        const size_t k = deltas[i].first;
        // (nor a copy, whose bytes are filled in after: review of 9 November 2026)
        if (k >= files.size() || k == i || is_delta[k] || copy_from[k] >= 0 || files[k]->member)
            throw std::runtime_error("manifest: " + files[i]->path + " is made from a file that is not carried as itself");
        try
        {
            bytes[i] = delta::apply(bytes[k], deltas[i].second, files[i]->size);
        }
        catch (const std::runtime_error& x)
        {
            throw std::runtime_error("manifest: " + files[i]->path + ": " + x.what());
        }
        std::vector<uint8_t>().swap(deltas[i].second);
    }
    // v33 draft: each copy the bytes of its first, as installed (any way but a copy), the same size.
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (copy_from[i] < 0) continue;
        const size_t k = size_t(copy_from[i]);
        if (k >= i || copy_from[k] >= 0 || files[k]->member || files[k]->size != files[i]->size || bytes[k].size() != files[i]->size)
            throw std::runtime_error("manifest: " + files[i]->path + " is a copy of a file that is not carried before it as itself, at its size");
        bytes[i] = bytes[k];
    }
    // (Each file let go once it is in the contents: the streams, its files and the contents were all
    // held to the end, about three times the files' size at once.)
    std::vector<uint8_t> contents;
    uint64_t made = 0; // (what was made, not what a listing claims: checked file by file below)
    for (const auto& b : bytes) made += b.size();
    contents.reserve(size_t(made));
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (files[i]->size == kSizeAsMade) files[i]->size = bytes[i].size(); // v7: an item is the size it is made
        if (bytes[i].size() != files[i]->size) throw std::runtime_error("the installer does not give " + files[i]->path + " (its size is wrong)");
        contents.insert(contents.end(), bytes[i].begin(), bytes[i].end());
        std::vector<uint8_t>().swap(bytes[i]);
    }
    return contents;
}

} // namespace

std::vector<uint8_t> read_file_bytes(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + file.generic_string());
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

BigUint binary_address(const std::vector<uint8_t>& bytes)
{
    // binary-v1: the bytes as one big-endian number, plus how many files are shorter, which is
    // "01" written once for each byte (binaryspace.hpp). Two hex conversions and an addition.
    static constexpr char kHex[] = "0123456789abcdef";
    std::string h, ones;
    h.reserve(bytes.size() * 2);
    ones.reserve(bytes.size() * 2);
    for (uint8_t b : bytes)
    {
        h += kHex[b >> 4];
        h += kHex[b & 15];
        ones += "01";
    }
    if (bytes.empty()) return BigUint();
    BigUint v = BigUint::from_hex(h);
    v += BigUint::from_hex(ones);
    return v;
}

std::vector<uint8_t> file_at(const BigUint& address)
{
    // Its length: the largest L with (256^L - 1) / 255 <= address, i.e. 256^L <= 255 a + 1.
    BigUint t = address;
    t.mul_small(255);
    t.add_small(1);
    const size_t length = (t.bit_length() - 1) / 8;
    std::vector<uint8_t> out(length);
    if (length == 0) return out;
    std::string ones;
    ones.reserve(length * 2);
    for (size_t i = 0; i < length; ++i) ones += "01";
    BigUint v = address;
    v -= BigUint::from_hex(ones);
    const std::string h = v.to_hex(length * 2);
    auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
    for (size_t i = 0; i < length; ++i) out[i] = uint8_t(nib(h[2 * i]) << 4 | nib(h[2 * i + 1]));
    return out;
}

std::string sha256_hex(const std::vector<uint8_t>& bytes)
{
    Sha256 s;
    s.update(std::span<const uint8_t>(bytes.data(), bytes.size()));
    return Sha256::hex(s.finish());
}

std::string sha256_file_hex(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + file.generic_string());
    Sha256 s;
    std::vector<char> buf(1 << 20);
    while (in)
    {
        in.read(buf.data(), std::streamsize(buf.size()));
        const std::streamsize got = in.gcount();
        if (got > 0) s.update(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(buf.data()), size_t(got)));
    }
    return Sha256::hex(s.finish());
}

std::string manifest_path(const fs::path& p, const fs::path& root)
{
    const std::u8string u = p.lexically_relative(root).generic_u8string();
    std::string out(u.begin(), u.end());
    if (std::any_of(out.begin(), out.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7F; }))
        throw std::runtime_error("a path with a control character (a tab, a line break...) in it cannot be listed: " + out);
    return out;
}

const char* Manifest::version() const
{
    return v34 ? kGifManifestVersion : v33 ? kMatchWaysManifestVersion : v32 ? kDeltaManifestVersion : v31 ? kSkeletonMembersManifestVersion : v30 ? kMixGroupsManifestVersion : v29 ? kMixedStreamManifestVersion : v28 ? kMix4ManifestVersion : v27 ? kMix3ManifestVersion : v26 ? kMix2ManifestVersion : v25 ? kPngManifestVersion : v24 ? kMixManifestVersion : v23 ? kRopeTriangleManifestVersion : v22 ? kRarManifestVersion : v21 ? kDeflateManifestVersion : v20 ? kNewestArchivesManifestVersion : more_archives ? kMoreArchivesManifestVersion : !graph.empty() ? kGraphManifestVersion : remake_gz ? kGzipManifestVersion : binary ? kBinaryManifestVersion : rope_above ? kRopeAboveManifestVersion : archives ? kArchivesManifestVersion : pieces ? kPiecesManifestVersion : trimmed ? kTrimmedManifestVersion : rope_groups ? kRopeGroupsManifestVersion : rope_lines ? kRopeLinesManifestVersion : rope_columns ? kRopeColumnsManifestVersion : roped ? kRopeManifestVersion : compact ? kCompactManifestVersion : minimal ? kMinimalManifestVersion : items ? kItemsManifestVersion : packed ? kPackedManifestVersion
         : with_contents ? kInstallManifestVersion : with_addresses ? kAddressManifestVersion : kManifestVersion;
}

bool Manifest::one_file_root() const { return entries.size() == 1 && !entries[0].dir && entries[0].path == root; }

namespace {

// v16: a dictionary as LZMA2's one-byte property (0xFF: carried as it is, dictionary 0), and back.
uint8_t dictionary_byte(uint32_t d)
{
    if (d == 0) return 0xFF;
    for (uint32_t p = 0; p <= 40; ++p)
        if ((p == 40 ? 0xFFFFFFFFu : (2u | (p & 1u)) << (p / 2 + 11)) == d) return uint8_t(p);
    throw std::logic_error("a dictionary LZMA2's property cannot name");
}

uint32_t dictionary_of_byte(uint8_t p)
{
    if (p == 0xFF) return 0;
    if (p > 40) throw std::runtime_error("manifest: a dictionary byte out of range");
    return p == 40 ? 0xFFFFFFFFu : (2u | (p & 1u)) << (p / 2 + 11);
}

// v32: the LZMA2 dictionary a stream's size gives, the one the packer chooses: the
// smallest 2 or 3 times a power of two that holds it, at least 4 KiB, at most 64 MiB.
uint32_t lzma2_dictionary_for(uint64_t n)
{
    for (uint32_t p = 0; p < 40; ++p)
    {
        const uint64_t d = uint64_t(2 | (p & 1)) << (p / 2 + 11);
        if (d >= 4096 && (d >= n || d >= (uint64_t(64) << 20))) return uint32_t(d);
    }
    return uint32_t(64) << 20;
}

// v32: an LZMA2 stream that is one chunk of LZMA data and its end: a control byte that resets the
// dictionary, the state and the settings (0xE0 to 0xFF), the size less one in 21 bits, the data's
// size less one in 16, the settings' byte, the data, then 0. Its settings' byte and where its data is.
constexpr uint8_t kLzma2DefaultProps = 93; // lc 3, lp 0, pb 2: (pb * 5 + lp) * 9 + lc
struct OneChunk
{
    uint8_t props = 0;
    size_t size = 0; // its data's, from byte 6
};
std::optional<OneChunk> one_chunk(std::span<const uint8_t> s, uint64_t bytes)
{
    if (s.size() < 8 || bytes == 0 || (s[0] & 0xE0) != 0xE0) return std::nullopt;
    const uint64_t u = ((uint64_t(s[0] & 0x1F) << 16) | (uint64_t(s[1]) << 8) | s[2]) + 1, p = ((uint64_t(s[3]) << 8) | s[4]) + 1;
    if (u != bytes || s.size() != 6 + p + 1 || s.back() != 0) return std::nullopt;
    return OneChunk{s[5], size_t(p)};
}

// v32: the LZMA2 stream again from one chunk's data alone (as one_chunk reads it).
std::vector<uint8_t> chunk_framed(std::span<const uint8_t> data, uint64_t bytes, uint8_t props)
{
    if (bytes == 0 || bytes > (uint64_t(1) << 21) || data.empty() || data.size() > (size_t(1) << 16) || props >= 225)
        throw std::runtime_error("manifest: a stream's one chunk of LZMA data that LZMA2 cannot frame");
    const uint64_t u = bytes - 1, p = data.size() - 1;
    std::vector<uint8_t> o = {uint8_t(0xE0 | (u >> 16)), uint8_t(u >> 8), uint8_t(u), uint8_t(p >> 8), uint8_t(p), props};
    o.insert(o.end(), data.begin(), data.end());
    o.push_back(0);
    return o;
}

// v32: whether a stream is written in its v32 head as LZMA2 with the dictionary its size gives, and
// as one chunk's data alone (SPECIFICATIONS v32).
bool implied_dictionary(const PackedStream& s) { return s.mixed.empty() && s.dictionary != 0 && s.dictionary == lzma2_dictionary_for(s.bytes); }
std::optional<OneChunk> v32_chunk(const PackedStream& s, std::span<const uint8_t> carried)
{
    return implied_dictionary(s) ? one_chunk(carried, s.bytes) : std::nullopt;
}

// v32: what a stream's bytes are carried as: one chunk's data alone, where it is one; else as they are.
std::span<const uint8_t> v32_carried(const PackedStream& s, std::span<const uint8_t> carried)
{
    if (const auto c = v32_chunk(s, carried)) return carried.subspan(6, c->size);
    return carried;
}

// v32: a stream in the head: its packed size (left out for the file's last part, which is what is
// left of the file), then a varint of its size times 4 and its form: 0 LZMA2 with the dictionary its
// size gives; 1 as before v32, a byte after (the dictionary's, 0xFF carried as it is, or 0xFE mixed,
// then its parameters' length and them); 2 one LZMA2 chunk's data alone, with the dictionary its
// size gives and lc 3, lp 0, pb 2; 3 the same with the chunk's settings' byte after.
void put_stream_v32(std::vector<uint8_t>& o, const PackedStream& s, std::span<const uint8_t> carried, bool last);

void put_stream_v32(std::vector<uint8_t>& o, const PackedStream& s, std::span<const uint8_t> carried, bool last)
{
    if (s.bytes >= (uint64_t(1) << 62)) throw std::logic_error("a stream too large for v32's head");
    const auto chunk = v32_chunk(s, carried);
    if (!last) sieve::write_varint(o, chunk ? chunk->size : s.packed);
    if (chunk)
    {
        const bool settings = chunk->props != kLzma2DefaultProps;
        sieve::write_varint(o, s.bytes * 4 + (settings ? 3 : 2));
        if (settings) o.push_back(chunk->props);
        return;
    }
    if (implied_dictionary(s)) return sieve::write_varint(o, s.bytes * 4);
    sieve::write_varint(o, s.bytes * 4 + 1);
    if (!s.mixed.empty())
    {
        o.push_back(0xFE);
        sieve::write_varint(o, s.mixed.size());
        o.insert(o.end(), s.mixed.begin(), s.mixed.end());
        return;
    }
    o.push_back(dictionary_byte(s.dictionary));
}

uint64_t get_varint_from(std::string_view in, size_t& at)
{
    uint64_t v = 0;
    if (const sieve::VarintFault f = sieve::read_varint(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(in.data()), in.size()), at, v);
        f != sieve::VarintFault::none)
        throw std::runtime_error(std::string("manifest: its head ") + sieve::varint_fault_text(f));
    return v;
}

std::string stream_line(const char* name, const PackedStream& s)
{
    return std::string("stream ") + name + " " + std::to_string(s.packed) + " " + std::to_string(s.bytes) + " " + std::to_string(s.dictionary) +
           (s.mixed.empty() ? std::string() : " mix4 " + s.mixed) + "\n";
}

// v7: an item's code (hex, after the "h" of its way) as bytes, and a varint of its length before it.
std::vector<uint8_t> code_bytes(std::string_view hex, const std::string& path)
{
    if (hex.size() % 2) throw std::runtime_error("manifest: " + path + "'s code is not whole bytes");
    std::vector<uint8_t> out;
    auto digit = [&](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        throw std::runtime_error("manifest: " + path + "'s code is not hex");
    };
    for (size_t i = 0; i < hex.size(); i += 2) out.push_back(uint8_t(digit(hex[i]) * 16 + digit(hex[i + 1])));
    return out;
}

} // namespace

std::string Manifest::text() const
{
    if (compact)
    {
        // v7: what the rest does not already give.
        std::string t = std::string(version()) + "\n";
        if (!one_file_root()) t += "root " + root + "\n";
        if (x86.packed) t += stream_line("x86", x86);
        if (lzma2.packed) t += stream_line("lzma2", lzma2);
        if (!trimmed || item_stream.packed || item_stream.bytes) t += stream_line("items", item_stream); // v12: none where empty
        if (roped) t += stream_line("rope", rope_stream);
        for (size_t k = 0; k < lines.size(); ++k)
            t += "line " + std::to_string(k) + " " + (line_codings.at(k).empty() ? std::to_string(line_widths.at(k)) : line_codings[k]) + " " + lines[k] + "\n";
        t += "tree " + tree + "\n";
        for (const UnpackedArchive& u : unpacked) // v14
        {
            t += "u\t" + u.format + "\t" + std::to_string(u.size) + "\t" + u.archive + "\t" + u.folder + "\n";
            if (u.program.empty()) continue;
            // v22: its recipe, and its members.
            auto num = [](const std::optional<int64_t>& v) { return v ? std::to_string(*v) : std::string("-"); };
            t += "ur\t" + u.program + "\t" + u.program_version + "\t" + u.sha256 + "\t" + u.how + "\t" + u.switches + "\n";
            for (const rar::Member& mb : u.members)
                t += std::string("um\t") + (mb.dir ? "d" : "f") + "\t" + std::to_string(mb.attributes) + "\t" + num(mb.mtime) + "\t" + num(mb.ctime) + "\t" +
                     num(mb.atime) + "\t" + mb.path + "\n";
        }
        for (const ManifestEntry& e0 : entries)
        {
            ManifestEntry e = e0;
            if (!e.remake.empty()) e.way = e.remake + " " + e.way; // v14
            if (e.dir) t += "d\t" + e.path + "\n";
            else if (e.way.rfind("item ", 0) == 0)
            {
                const std::string way = e.way.substr(0, e.way.find(' ', 5));
                if (e.sha256 == "-") t += "i\t" + way.substr(5) + "\t" + e.path + "\n";
                else t += "f\t" + std::to_string(e.size) + "\t" + e.sha256 + "\t" + way + "\t" + e.path + "\n"; // --item-hashes
            }
            else if (e.sha256 == "-") t += "f\t" + std::to_string(e.size) + "\t" + e.way + "\t" + e.path + "\n";
            else t += "f\t" + std::to_string(e.size) + "\t" + e.sha256 + "\t" + e.way + "\t" + e.path + "\n"; // --file-hashes
        }
        // v18: the map's text, each of its lines after "g<TAB>" (so its own "end" is not the listing's).
        for (size_t at = 0; at < graph.size();)
        {
            const size_t nl = graph.find('\n', at);
            if (nl == std::string::npos) throw std::logic_error("a graph part whose last line has no line feed");
            t += "g\t" + graph.substr(at, nl - at) + "\n";
            at = nl + 1;
        }
        t += "end\n";
        return t;
    }
    std::string t = std::string(minimal ? kMinimalManifestVersion : items ? kItemsManifestVersion : packed ? kPackedManifestVersion : with_contents ? kInstallManifestVersion : with_addresses ? kAddressManifestVersion : kManifestVersion) + "\n";
    t += "root " + root + "\n";
    t += "files " + std::to_string(files) + "\n";
    t += "bytes " + std::to_string(bytes) + "\n";
    if (packed)
        for (const auto& [name, s] : {std::pair<const char*, const PackedStream*>{"x86", &x86}, {"lzma2", &lzma2}})
            t += std::string("stream ") + name + " " + std::to_string(s->packed) + " " + std::to_string(s->bytes) + " " + std::to_string(s->dictionary) + "\n";
    if (minimal) t += "stream items " + std::to_string(item_stream.packed) + " " + std::to_string(item_stream.bytes) + " " + std::to_string(item_stream.dictionary) + "\n";
    if (items)
    {
        for (size_t k = 0; k < lines.size(); ++k)
            t += "line " + std::to_string(k) + " " + (minimal ? std::to_string(line_widths.at(k)) + " " : std::string()) + lines[k] + "\n";
        t += "tree " + tree + "\n";
    }
    for (const ManifestEntry& e : entries)
    {
        if (e.dir) t += "d\t" + e.path + "\n";
        else
        {
            // v6: an item's way is "item K", its place in the items stream.
            std::string way = e.way;
            if (minimal && way.rfind("item ", 0) == 0) way = way.substr(0, way.find(' ', 5));
            t += "f\t" + std::to_string(e.size) + "\t" + e.sha256 + "\t" + (packed ? way + "\t" : with_addresses ? e.address + "\t" : std::string()) +
                 e.path + "\n";
        }
    }
    t += "end\n";
    return t;
}

namespace {

// A place (hex) as `width` raw bytes, most significant first, and back: v6's items stream. (Here
// rather than with the lines, so that sieve-install, which has none of them, can read v6 too.)
std::vector<uint8_t> raw_place(std::string_view hex, uint32_t width, const std::string& path)
{
    std::string h(hex.substr(std::min(hex.find_first_not_of('0'), hex.size())));
    if (h.size() > size_t(width) * 2) throw std::runtime_error("manifest: " + path + "'s place is wider than its line's places");
    h.insert(0, size_t(width) * 2 - h.size(), '0');
    std::vector<uint8_t> out(width);
    auto digit = [&](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        throw std::runtime_error("manifest: " + path + "'s place is not hex");
    };
    for (uint32_t i = 0; i < width; ++i) out[i] = uint8_t(digit(h[2 * i]) * 16 + digit(h[2 * i + 1]));
    return out;
}

// (items.cpp's place_hex is the same, but sieve-install, which has none of the lines, links this file alone.)
std::string hex_place(const uint8_t* b, uint32_t width)
{
    return width == 0 ? std::string("0") : sieve::hex_of(std::span<const uint8_t>(b, width));
}

// The line an item's way ("item K ...") names.
size_t item_line_of(const ManifestEntry& e, size_t lines)
{
    const size_t sp = e.way.find(' ', 5);
    const size_t k = size_t(std::stoull(e.way.substr(5, sp == std::string::npos ? std::string::npos : sp - 5)));
    if (k >= lines) throw std::runtime_error("manifest: " + e.path + " names a line it does not list");
    return k;
}

} // namespace

std::vector<uint8_t> Manifest::items_stream() const
{
    std::vector<uint8_t> out;
    for (const ManifestEntry& e : entries)
    {
        if (e.dir || e.way.rfind("item ", 0) != 0) continue;
        const size_t k = item_line_of(e, lines.size());
        const size_t sp = e.way.find(' ', 5);
        if (sp == std::string::npos) throw std::runtime_error("manifest: " + e.path + " has no place to carry");
        if (compact && !line_codings.at(k).empty())
        {
            // v7: a coded place, its length first.
            if (e.way.size() < sp + 2 || e.way[sp + 1] != 'h') throw std::runtime_error("manifest: " + e.path + " has no code for its line");
            const std::vector<uint8_t> b = code_bytes(std::string_view(e.way).substr(sp + 2), e.path);
            sieve::write_varint(out, b.size());
            out.insert(out.end(), b.begin(), b.end());
            continue;
        }
        const std::vector<uint8_t> b = raw_place(std::string_view(e.way).substr(sp + 1), line_widths.at(k), e.path);
        out.insert(out.end(), b.begin(), b.end());
    }
    return out;
}

std::string listing_body(const Manifest& m)
{
    // The text's lines after its first, its root's and its streams', the tree's left out, up to "end".
    const std::string t = m.text();
    std::string body;
    size_t at = t.find('\n') + 1;
    while (at < t.size())
    {
        const size_t nl = t.find('\n', at);
        const std::string_view line(t.data() + at, nl - at);
        at = nl + 1;
        if (line == "end") break;
        if (line.rfind("root ", 0) == 0 || line.rfind("stream ", 0) == 0 || line.rfind("tree ", 0) == 0) continue;
        body.append(line);
        body += '\n';
    }
    return body;
}

// ---- v20: the listing's body in bytes (IDEAS §19.90). Each of its text lines is one record, read
// back into that same line, so everything after the reading is the text's as before.
//   1  a folder:  its path (as below)
//   2  a file:    its size (a varint), its way (as below), its path
//   3  any other line as it is: a varint of its length, then it ("line" lines, a map's "g" lines)
//   4  an archive carried as its contents ("u"): its format (as below), its size, the archive's path
//      and the folder's, each a varint of its length and then it
//   5  a "line" line: what follows "line ", then a line feed
// A path: a varint of how much of it is the last path's (a folder's or a file's) and of the rest's
// length, then the rest. A way: a byte, 1 "raw"; 3 "rope", 4 "pieces", each then a varint of the
// rest's length and the rest; 2 an archive remade on installing, its format, then the rest of its
// recipe as text (a varint of its length, then it) and its inner way; 0 any other, as text. A format:
// a varint of its number in kArchiveFormats, 0 for one not there, then its name as text.

static const char* const kArchiveFormats[] = {nullptr, "xz", "gz", "bz2", "zst", "lz4", "br", "lzma", "lz", "7z", "zip", "rar", "cab", "iso", "lha", "cpio", "ar", "warc",
                                              "sk", // (v21: 18, a skeleton and what it holds: a gzip, zip or 7z made again)
                                              "stb", // (v25: 19, a PNG stb_image_write made, made again from its pixels)
                                              "skm", // (v31: 20, a skeleton, what it holds carried as its own files)
                                              "jbr", // (v32: 21, a JPEG made again from its brunsli form)
                                              "pngr", // (v32: 22, a PNG re-saved at its smallest from its head and rows)
                                              "skr", // (v32: 23, a PNG made again exactly, its rows carried unfiltered)
                                              "spn", // (v33 draft: 24, a text with binary it writes out carried decoded, spans-v1)
                                              "gif", // (v34: 25, a GIF made again from its skeleton and its frames' colour indices)
                                              "flac", // (v34: 26, a WAV made again from its samples as FLAC codes them and its skeleton)
                                              "tiff", // (v34: 27, a TIFF made again from its skeleton and what its strips hold)
                                              "pcx", // (v34: 28, a PCX made again from its pixels and its header)
                                              "pmp"}; // (v34: 29, an MP3 made again from packMP3's form of it)

int archive_format_number(const std::string& name)
{
    for (int i = 1; i < int(std::size(kArchiveFormats)); ++i)
        if (name == kArchiveFormats[i]) return i;
    return 0;
}

std::string archive_format_name(int number)
{
    return number > 0 && number < int(std::size(kArchiveFormats)) ? std::string(kArchiveFormats[number]) : std::string();
}

// A remade archive's recipe: its words before the inner way (with the kind), by kind; 0 for none.
static int recipe_words(std::string_view way)
{
    const std::string_view kind = way.substr(0, way.find(' '));
    return kind == "xz" ? 4 : kind == "gz" ? 5 : kind == "bz2" ? 3 : kind == "zst" ? 6 : kind == "lz4" ? 8 : kind == "br" ? 4 : kind == "lzma" ? 3 :
           kind == "sk" ? 3 : kind == "stb" ? 7 : kind == "skm" ? 3 : kind == "jbr" ? 2 : kind == "pngr" ? 6 : kind == "skr" ? 6 : kind == "spn" ? 3 : kind == "gif" ? 4 : kind == "flac" ? 3 : kind == "tiff" ? 3 : kind == "pcx" ? 3 : kind == "pmp" ? 2 : 0;
}

static void put_text(std::vector<uint8_t>& o, std::string_view t)
{
    sieve::write_varint(o, t.size());
    o.insert(o.end(), t.begin(), t.end());
}

// v32: a recipe's word in the listing in bytes: a varint of twice the number for a
// word that is a number as Sieve writes one (digits only, no leading zero, below 2^62), else of twice
// its length and one, then the word.
static bool plain_number(std::string_view w)
{
    if (w.empty() || w.size() > 18 || (w.size() > 1 && w[0] == '0')) return false;
    for (const char c : w)
        if (c < '0' || c > '9') return false;
    return true;
}

static void put_way(std::vector<uint8_t>& o, std::string_view way, bool v32)
{
    if (way == "raw") return o.push_back(1);
    if (const int w = recipe_words(way); w > 0)
    {
        size_t at = 0;
        for (int k = 0; k < w && at != std::string_view::npos; ++k) at = way.find(' ', at + 1);
        const std::string kind(way.substr(0, way.find(' ')));
        if (at != std::string_view::npos && archive_format_number(kind) > 0)
        {
            o.push_back(2);
            sieve::write_varint(o, uint64_t(archive_format_number(kind)));
            const std::string_view rest = way.substr(kind.size() + 1, at - kind.size() - 1);
            if (!v32) put_text(o, rest);
            else
                for (size_t p = 0; p <= rest.size();)
                {
                    const size_t sp = std::min(rest.find(' ', p), rest.size());
                    const std::string_view word = rest.substr(p, sp - p);
                    if (plain_number(word)) sieve::write_varint(o, std::stoull(std::string(word)) * 2);
                    else
                    {
                        sieve::write_varint(o, uint64_t(word.size()) * 2 + 1);
                        o.insert(o.end(), word.begin(), word.end());
                    }
                    p = sp + 1;
                }
            return put_way(o, way.substr(at + 1), v32);
        }
    }
    for (const auto& [code, word] : {std::pair<uint8_t, std::string_view>{3, "rope "}, {4, "pieces "}})
        if (way.substr(0, word.size()) == word)
        {
            o.push_back(code);
            return put_text(o, way.substr(word.size()));
        }
    o.push_back(0);
    put_text(o, way);
}


std::vector<uint8_t> listing_to_bytes(const std::string& body, bool v32)
{
    std::vector<uint8_t> o;
    std::string last; // the last path written
    auto put_path = [&](std::string_view p) {
        size_t same = 0;
        while (same < p.size() && same < last.size() && p[same] == last[same]) ++same;
        sieve::write_varint(o, same);
        put_text(o, p.substr(same));
        last.assign(p);
    };
    for (size_t at = 0; at < body.size();)
    {
        const size_t nl = body.find('\n', at);
        if (nl == std::string::npos) throw std::logic_error("a listing whose last line has no line feed");
        const std::string_view line(body.data() + at, nl - at);
        at = nl + 1;
        std::vector<std::string_view> f;
        for (size_t p = 0;;)
        {
            const size_t tab = line.find('\t', p);
            f.push_back(line.substr(p, tab == std::string_view::npos ? std::string_view::npos : tab - p));
            if (tab == std::string_view::npos) break;
            p = tab + 1;
        }
        if (f.size() == 2 && f[0] == "d")
        {
            o.push_back(1);
            put_path(f[1]);
        }
        else if (f.size() == 4 && f[0] == "f" && decimal(f[1]))
        {
            o.push_back(2);
            sieve::write_varint(o, std::stoull(std::string(f[1])));
            put_way(o, f[2], v32);
            put_path(f[3]);
        }
        else if (f.size() == 5 && f[0] == "u" && decimal(f[2]))
        {
            o.push_back(4);
            const int n = archive_format_number(std::string(f[1]));
            sieve::write_varint(o, uint64_t(n));
            if (!n) put_text(o, f[1]);
            sieve::write_varint(o, std::stoull(std::string(f[2])));
            put_text(o, f[3]);
            put_text(o, f[4]);
        }
        else if (line.substr(0, 5) == "line " && line.find('\n') == std::string_view::npos)
        {
            o.push_back(5);
            o.insert(o.end(), line.begin() + 5, line.end());
            o.push_back('\n');
        }
        else
        {
            o.push_back(3);
            put_text(o, line);
        }
    }
    if (listing_from_bytes(std::string_view(reinterpret_cast<const char*>(o.data()), o.size()), v32) != body)
        throw std::logic_error("a listing in bytes that does not read back as its text");
    return o;
}

std::string listing_from_bytes(std::string_view b, bool v32)
{
    size_t at = 0;
    auto byte = [&]() {
        if (at >= b.size()) throw std::runtime_error("manifest: its listing ends early");
        return uint8_t(b[at++]);
    };
    // (A line kept as it is may hold tabs, a "g" line's or a "line" line's; anything else, neither.)
    auto text = [&](bool tabs = false) {
        const uint64_t n = get_varint_from(b, at);
        if (n > b.size() - at) throw std::runtime_error("manifest: its listing ends early");
        const std::string_view t = b.substr(at, size_t(n));
        at += size_t(n);
        if (t.find_first_of(tabs ? "\n" : "\t\n") != std::string_view::npos)
            throw std::runtime_error("manifest: its listing has a tab or a line feed where it may not");
        return std::string(t);
    };
    std::string last, out;
    // (Each path may take the last one's start, so a short listing could name paths whose text grows
    // as the square of its records: 223 KB of them took 3.9 GB, review of 9 November 2026. A path is
    // held to 32,767 bytes, Windows' longest, and all of them to 64 MiB or 200 times the listing.)
    uint64_t named = 0;
    const uint64_t most_named = std::max<uint64_t>(uint64_t(64) << 20, uint64_t(b.size()) * 200);
    auto path = [&]() {
        const uint64_t same = get_varint_from(b, at);
        if (same > last.size()) throw std::runtime_error("manifest: its listing shares more of a path than the last had");
        last = last.substr(0, size_t(same)) + text();
        if (last.size() > 32767) throw std::runtime_error("manifest: its listing names a path longer than any folder holds");
        if ((named += last.size()) > most_named) throw std::runtime_error("manifest: its listing names more than its size could hold");
        return last;
    };
    std::function<std::string(int)> way = [&](int depth) -> std::string {
        if (depth > 4) throw std::runtime_error("manifest: its listing's way is nested too deeply");
        switch (byte())
        {
        case 0: return text();
        case 1: return "raw";
        case 2:
        {
            const std::string kind = archive_format_name(int(get_varint_from(b, at)));
            if (kind.empty() || !recipe_words(kind + " ")) throw std::runtime_error("manifest: its listing names an archive's kind this Sieve does not know");
            std::string rest;
            if (!v32) rest = text();
            else
                // v32: each word after the kind (as many as the kind has) a number or a word (put_way).
                for (int k = 1; k < recipe_words(kind + " "); ++k)
                {
                    const uint64_t t = get_varint_from(b, at);
                    if (k > 1) rest += ' ';
                    if (!(t & 1)) rest += std::to_string(t / 2);
                    else
                    {
                        if (t / 2 > b.size() - at) throw std::runtime_error("manifest: its listing ends early");
                        const std::string_view word = b.substr(at, size_t(t / 2));
                        at += size_t(t / 2);
                        if (word.empty() || plain_number(word) || word.find_first_of(" \t\n") != std::string_view::npos)
                            throw std::runtime_error("manifest: its listing has a recipe's word written as no Sieve writes it");
                        rest += word;
                    }
                }
            return kind + " " + rest + " " + way(depth + 1);
        }
        case 3: return "rope " + text();
        case 4: return "pieces " + text();
        default: throw std::runtime_error("manifest: its listing has a way this Sieve does not know");
        }
    };
    while (at < b.size())
    {
        switch (byte())
        {
        case 1: out += "d\t" + path() + "\n"; break;
        case 2:
        {
            const uint64_t size = get_varint_from(b, at);
            const std::string w = way(0);
            out += "f\t" + std::to_string(size) + "\t" + w + "\t" + path() + "\n";
            break;
        }
        case 3: out += text(true) + "\n"; break;
        case 5:
        {
            const size_t nl = b.find('\n', at);
            if (nl == std::string_view::npos) throw std::runtime_error("manifest: its listing ends early");
            out += "line " + std::string(b.substr(at, nl - at)) + "\n";
            at = nl + 1;
            break;
        }
        case 4:
        {
            const int n = int(get_varint_from(b, at));
            const std::string name = n ? archive_format_name(n) : text();
            if (name.empty()) throw std::runtime_error("manifest: its listing names an archive's format this Sieve does not know");
            const uint64_t size = get_varint_from(b, at);
            const std::string archive = text(), folder = text();
            out += "u\t" + name + "\t" + std::to_string(size) + "\t" + archive + "\t" + folder + "\n";
            break;
        }
        default: throw std::runtime_error("manifest: its listing has a record this Sieve does not know");
        }
    }
    return out;
}

// v16: "sieve" and 16 (17, 18: v17, v18); flags (1 root, 2 x86, 4 lzma2, 8 items, 16 rope, 32 the body packed,
// 64 a graph part, v18 only); the
// root (a varint of its length, then it); each stream present, its packed size and size as varints
// and its dictionary's byte (the rope's, its size alone: it is carried as it is); the tree's SHA-256
// as 32 bytes; the body: packed, its packed size, size and dictionary's byte, then it as LZMA2; else
// its size, then it.
static std::vector<uint8_t> binary_head(const Manifest& m)
{
    std::vector<uint8_t> o = {'s', 'i', 'e', 'v', 'e', uint8_t(m.v34 ? 34 : m.v33 ? 33 : m.v32 ? 32 : m.v31 ? 31 : m.v30 ? 30 : m.v29 ? 29 : m.v28 ? 28 : m.v27 ? 27 : m.v26 ? 26 : m.v25 ? 25 : m.v24 ? 24 : m.v23 ? 23 : m.v22 ? 22 : m.v21 ? 21 : m.v20 ? 20 : m.more_archives ? 19 : !m.graph.empty() ? 18 : m.remake_gz ? 17 : 16)};
    const bool root = !m.one_file_root(), items = !m.trimmed || m.item_stream.packed || m.item_stream.bytes;
    const bool body_packed = m.listing_stream.packed != 0;
    o.push_back(uint8_t((root ? 1 : 0) | (m.x86.packed ? 2 : 0) | (m.lzma2.packed ? 4 : 0) | (items ? 8 : 0) | (m.roped ? 16 : 0) |
                        (body_packed ? 32 : 0) | (m.graph.empty() ? 0 : 64) | (m.v20 && m.body_text ? 128 : 0))); // v18: 64, a graph part; v20: 128, the body as text
    if (root)
    {
        sieve::write_varint(o, m.root.size());
        o.insert(o.end(), m.root.begin(), m.root.end());
    }
    auto stream = [&](const PackedStream& s) {
        sieve::write_varint(o, s.packed);
        sieve::write_varint(o, s.bytes);
        if (!s.mixed.empty())
        {
            // v29: mixed, its parameters after.
            o.push_back(0xFE);
            sieve::write_varint(o, s.mixed.size());
            o.insert(o.end(), s.mixed.begin(), s.mixed.end());
            return;
        }
        o.push_back(dictionary_byte(s.dictionary));
    };
    if (m.v32)
    {
        // v32: each stream in its v32 form (put_stream_v32), the file's last part's
        // packed size left out.
        if (m.streams.size() != m.x86.packed + m.lzma2.packed) throw std::logic_error("streams whose sizes do not add up");
        const std::span<const uint8_t> all(m.streams);
        const int last = m.roped ? 16 : items ? 8 : m.lzma2.packed ? 4 : m.x86.packed ? 2 : 0;
        if (m.x86.packed) put_stream_v32(o, m.x86, all.subspan(0, size_t(m.x86.packed)), last == 2);
        if (m.lzma2.packed) put_stream_v32(o, m.lzma2, all.subspan(size_t(m.x86.packed), size_t(m.lzma2.packed)), last == 4);
        if (items) put_stream_v32(o, m.item_stream, m.items_carried, last == 8);
        if (m.roped && last != 16) sieve::write_varint(o, m.rope_stream.packed);
    }
    else
    {
        if (m.x86.packed) stream(m.x86);
        if (m.lzma2.packed) stream(m.lzma2);
        if (items) stream(m.item_stream);
        if (m.roped) sieve::write_varint(o, m.rope_stream.packed);
    }
    if (m.tree.size() != 64) throw std::logic_error("a tree's SHA-256 that is not 64 hex digits");
    for (size_t i = 0; i < 64; i += 2) o.push_back(uint8_t(std::stoul(m.tree.substr(i, 2), nullptr, 16)));
    if (body_packed)
    {
        if (m.listing_of != listing_body(m)) throw std::logic_error("Sieve instructions changed after their listing was packed");
        if (m.v32)
        {
            put_stream_v32(o, m.listing_stream, m.listing_carried, false);
            const std::span<const uint8_t> c = v32_carried(m.listing_stream, m.listing_carried);
            o.insert(o.end(), c.begin(), c.end());
        }
        else
        {
            stream(m.listing_stream);
            o.insert(o.end(), m.listing_carried.begin(), m.listing_carried.end());
        }
    }
    else
    {
        // (v20: the body in bytes; before it, as text.)
        const std::string text = listing_body(m);
        const std::vector<uint8_t> body = m.v20 && !m.body_text ? listing_to_bytes(text, m.v32) : std::vector<uint8_t>(text.begin(), text.end());
        sieve::write_varint(o, body.size());
        o.insert(o.end(), body.begin(), body.end());
    }
    return o;
}

std::vector<uint8_t> Manifest::file() const
{
    const std::string t = text();
    std::vector<uint8_t> out;
    out.reserve(t.size() + (packed ? streams.size() : contents.size()));
    if (binary)
    {
        // v16: the head in bytes, then the body (its listing's lines after the streams', the tree's
        // left out, "end" too), as carried.
        out = binary_head(*this);
        if (v32)
        {
            // v32: each stream as its head says it is carried (v32_carried).
            const std::span<const uint8_t> all(streams);
            for (const std::span<const uint8_t> c : {v32_carried(x86, all.subspan(0, size_t(x86.packed))),
                                                     v32_carried(lzma2, all.subspan(size_t(x86.packed), size_t(lzma2.packed))),
                                                     (!trimmed || item_stream.packed || item_stream.bytes) ? v32_carried(item_stream, items_carried)
                                                                                                         : std::span<const uint8_t>(items_carried)})
                out.insert(out.end(), c.begin(), c.end());
        }
        else
        {
            out.insert(out.end(), streams.begin(), streams.end());
            out.insert(out.end(), items_carried.begin(), items_carried.end());
        }
        if (roped) out.insert(out.end(), rope_carried.begin(), rope_carried.end());
        return out;
    }
    if (compact && listing_stream.packed)
    {
        // v7: its first line, the listing's line, then the listing as carried.
        if (listing_of != t) throw std::logic_error("Sieve instructions changed after their listing was packed");
        const std::string head = t.substr(0, t.find('\n') + 1) + stream_line("listing", listing_stream).substr(7);
        out.insert(out.end(), head.begin(), head.end());
        out.insert(out.end(), listing_carried.begin(), listing_carried.end());
    }
    else out.insert(out.end(), t.begin(), t.end());
    if (minimal)
    {
        // v6: the two streams, then the items stream as carried.
        out.insert(out.end(), streams.begin(), streams.end());
        out.insert(out.end(), items_carried.begin(), items_carried.end());
        if (roped) out.insert(out.end(), rope_carried.begin(), rope_carried.end());
    }
    else if (packed) out.insert(out.end(), streams.begin(), streams.end());
    else if (with_contents) out.insert(out.end(), contents.begin(), contents.end());
    return out;
}

Manifest manifest_of_file(const fs::path& file)
{
    if (!fs::is_regular_file(file)) throw std::runtime_error(file.generic_string() + " is not a file");
    Manifest m;
    const std::u8string name = fs::absolute(file).filename().u8string();
    m.root = std::string(name.begin(), name.end());
    ManifestEntry e;
    e.path = m.root;
    if (std::any_of(e.path.begin(), e.path.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7F; }))
        throw std::runtime_error("a name with a control character (a tab, a line break...) in it cannot be listed: " + e.path);
    e.size = uint64_t(fs::file_size(file));
    e.sha256 = vault::hash_checked_file(file, e.path); // read once: its hash, and the vault's check
    m.entries.push_back(e);
    m.files = 1;
    m.bytes = e.size;
    return m;
}

Manifest walk_folder(const fs::path& root_in, const std::vector<std::string>* only)
{
    const fs::path root = fs::absolute(root_in).lexically_normal();
    if (!fs::is_directory(root)) throw std::runtime_error(root_in.generic_string() + " is not a folder");
    Manifest m;
    {
        // The folder's own name; for a path ending in a separator, the part before it.
        fs::path r = root;
        if (!r.has_filename()) r = r.parent_path();
        const std::u8string u = r.filename().generic_u8string();
        m.root = std::string(u.begin(), u.end());
    }
    // The files' places in m.entries and their paths on disk, hashed and checked by the vault after
    // the listing, on every core (one file at a time, 100 copies of a 1.2 MB JPEG took 7.8 s here,
    // 3.3 s of it the vault's picture check).
    std::vector<std::pair<size_t, fs::path>> to_hash;
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::none); it != fs::recursive_directory_iterator(); ++it)
    {
        const fs::directory_entry& d = *it;
        // (only the names chosen, where some were: what else is directly in the root left unread)
        if (only && it.depth() == 0)
        {
            const std::u8string n = d.path().filename().generic_u8string();
            if (std::find(only->begin(), only->end(), std::string(n.begin(), n.end())) == only->end())
            {
                if (d.is_directory()) it.disable_recursion_pending();
                continue;
            }
        }
        if (d.is_symlink())
        {
            ++m.skipped;
            if (d.is_directory()) it.disable_recursion_pending();
            continue;
        }
        ManifestEntry e;
        if (d.is_directory())
        {
            e.dir = true;
            e.path = manifest_path(d.path(), root) + "/";
        }
        else if (d.is_regular_file())
        {
            e.path = manifest_path(d.path(), root);
            e.size = uint64_t(d.file_size());
            to_hash.emplace_back(m.entries.size(), d.path()); // read once, below: its hash, and the vault's check
            ++m.files;
            m.bytes += e.size;
        }
        else
        {
            ++m.skipped; // devices, sockets and the like: not files anyone can install
            continue;
        }
        m.entries.push_back(std::move(e));
    }
    {
        // Where a file cannot be read or the vault withholds it, the first such in the listing's
        // order is the one reported, as when they were read one at a time; files after it are
        // not read.
        std::atomic<size_t> next{0}, failed{to_hash.size()};
        std::vector<std::exception_ptr> why(to_hash.size());
        auto work = [&] {
            for (size_t k; (k = next.fetch_add(1)) < to_hash.size();)
            {
                if (k > failed.load()) continue;
                ManifestEntry& e = m.entries[to_hash[k].first];
                try
                {
                    e.sha256 = vault::hash_checked_file(to_hash[k].second, e.path);
                }
                catch (...)
                {
                    why[k] = std::current_exception();
                    for (size_t f = failed.load(); k < f && !failed.compare_exchange_weak(f, k);)
                    {
                    }
                }
            }
        };
        const size_t n = std::min<size_t>(pack_threads(), to_hash.size());
        std::vector<std::thread> pool;
        for (size_t t = 1; t < n; ++t) pool.emplace_back(work);
        work();
        for (std::thread& t : pool) t.join();
        if (failed.load() < to_hash.size()) std::rethrow_exception(why[failed.load()]);
    }
    // By the paths' bytes, as unsigned bytes, so the order is the same on every system (char is
    // signed on some, which would put every non-ASCII name first).
    std::sort(m.entries.begin(), m.entries.end(), [](const ManifestEntry& a, const ManifestEntry& b) {
        return std::lexicographical_compare(a.path.begin(), a.path.end(), b.path.begin(), b.path.end(),
                                            [](char x, char y) { return uint8_t(x) < uint8_t(y); });
    });
    return m;
}

void add_addresses(Manifest& m, const std::filesystem::path& root_in)
{
    const fs::path root = fs::absolute(root_in).lexically_normal();
    for (ManifestEntry& e : m.entries)
    {
        if (e.dir) continue;
        const BigUint a = binary_address(read_file_bytes(root / fs::path(std::u8string(e.path.begin(), e.path.end()))));
        e.address = a.is_zero() ? "0" : a.to_hex();
    }
    m.with_addresses = true;
}

void add_contents(Manifest& m, const std::filesystem::path& root_in)
{
    const fs::path root = fs::absolute(root_in).lexically_normal();
    m.contents.clear();
    m.contents.reserve(size_t(m.bytes));
    for (const ManifestEntry& e : m.entries)
    {
        if (e.dir) continue;
        const auto b = read_file_bytes(root / fs::path(std::u8string(e.path.begin(), e.path.end())));
        if (b.size() != e.size || sha256_hex(b) != e.sha256) throw std::runtime_error(e.path + " changed while the folder was being read");
        m.contents.insert(m.contents.end(), b.begin(), b.end());
    }
    m.with_contents = true;
    m.with_addresses = false;
}

// Whether a path from Sieve instructions could point outside the folder being installed: an
// absolute path, a drive, a backslash, or a part that is "." or ".." (a name with dots in it is
// fine; so is one "/" at the end, a folder's). Every path installing writes to, or hands to another
// program, goes through this when the instructions are read.
// A path as an error message may show it: a control character written as \xNN, never sent to the
// terminal as it is (review of 9 November 2026).
static std::string shown(const std::string& p)
{
    std::string out;
    for (const char c : p)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F)
        {
            char hex[8];
            std::snprintf(hex, sizeof hex, "\\x%02X", unsigned(static_cast<unsigned char>(c)));
            out += hex;
        }
        else
            out += c;
    return out;
}

static bool leaves_folder(const std::string& p)
{
    if (p.empty() || p[0] == '/' || p.find(':') != std::string::npos || p.find('\\') != std::string::npos) return true;
    // (9 November 2026, review: a control character or a NUL in a name, which Windows refuses and
    // which elsewhere could print as a terminal's escape or, at a NUL, name another file)
    for (const char c : p)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) return true;
    for (size_t at = 0; at <= p.size();)
    {
        size_t slash = p.find('/', at);
        if (slash == std::string::npos) slash = p.size();
        const std::string part = p.substr(at, slash - at);
        if (part == "." || part == ".." || (part.empty() && slash != p.size())) return true;
        at = slash + 1;
    }
    return false;
}

namespace {
// (listing_of_installer: this thread's parse reads the head and the listing only, decoding nothing)
thread_local bool t_listing_only = false;
} // namespace

Manifest Manifest::parse(std::string_view whole, std::vector<uint8_t>* release)
{
    // v16: the head in bytes, read back into v15's text (its root's and streams' lines, its lines,
    // the tree's, the rest of its body, "end"), followed by what follows it.
    if (whole.size() >= 6 && whole.substr(0, 5) == "sieve" && uint8_t(whole[5]) >= 16 && uint8_t(whole[5]) <= 34)
    {
        const uint8_t v = uint8_t(whole[5]);
        size_t at = 6;
        if (at >= whole.size()) throw std::runtime_error("manifest: its head ends early");
        const uint8_t flags = uint8_t(whole[at++]);
        if (((flags & 0x80) && v < 20) || ((flags & 64) && v < 18)) throw std::runtime_error("manifest: its head has flags this Sieve does not know");
        if (v == 18 && !(flags & 64)) throw std::runtime_error("manifest: v18 without its graph part");
        // (v17's text is v15's with gzip remade allowed, v18's with a graph part too, v19's with bzip2
        // and zstd as well: its first line says so.)
        std::string text =
            std::string(v == 34 ? kGifManifestVersion : v == 33 ? kMatchWaysManifestVersion : v == 32 ? kDeltaManifestVersion : v == 31 ? kSkeletonMembersManifestVersion : v == 30 ? kMixGroupsManifestVersion : v == 29 ? kMixedStreamManifestVersion : v == 28 ? kMix4ManifestVersion : v == 27 ? kMix3ManifestVersion : v == 26 ? kMix2ManifestVersion : v == 25 ? kPngManifestVersion : v == 24 ? kMixManifestVersion : v == 23 ? kRopeTriangleManifestVersion : v == 22 ? kRarManifestVersion : v == 21 ? kDeflateManifestVersion : v == 20 ? kNewestArchivesManifestVersion : v == 19 ? kMoreArchivesManifestVersion : v == 18 ? kGraphManifestVersion : v == 17 ? kGzipManifestVersion : kRopeAboveManifestVersion) + "\n";
        auto take = [&](uint64_t n) {
            if (n > whole.size() - at) throw std::runtime_error("manifest: its head ends early");
            const std::string_view v = whole.substr(at, size_t(n));
            at += size_t(n);
            return v;
        };
        if (flags & 1)
        {
            const uint64_t n = get_varint_from(whole, at);
            text += "root " + std::string(take(n)) + "\n";
        }
        auto stream = [&]() {
            const uint64_t packed = get_varint_from(whole, at), bytes = get_varint_from(whole, at);
            const uint8_t b = uint8_t(take(1)[0]);
            if (b == 0xFE && v >= 29)
            {
                // v29: mixed, its parameters after.
                const uint64_t n = get_varint_from(whole, at);
                return PackedStream{packed, bytes, 0, std::string(take(n))};
            }
            return PackedStream{packed, bytes, dictionary_of_byte(b)};
        };
        // v32: each stream in its v32 form (put_stream_v32), its line made once the
        // head is read, since the file's last part's size is what is left of the file.
        struct Part32
        {
            const char* name = "";
            PackedStream s;
            int form = 1; // put_stream_v32's; -1 the rope's stream (its size alone)
            uint8_t props = kLzma2DefaultProps;
            bool sized = true;
        };
        std::vector<Part32> parts;
        auto stream32 = [&](const char* name, bool last) {
            Part32 p;
            p.name = name;
            if (last) p.sized = false;
            else p.s.packed = get_varint_from(whole, at);
            const uint64_t m4 = get_varint_from(whole, at);
            p.s.bytes = m4 >> 2;
            p.form = int(m4 & 3);
            if (p.form == 1)
            {
                const uint8_t b = uint8_t(take(1)[0]);
                if (b == 0xFE) p.s.mixed = std::string(take(get_varint_from(whole, at)));
                else p.s.dictionary = dictionary_of_byte(b);
            }
            else
            {
                p.s.dictionary = lzma2_dictionary_for(p.s.bytes);
                if (p.form == 3) p.props = uint8_t(take(1)[0]);
            }
            return p;
        };
        const int last32 = (flags & 16) ? 16 : (flags & 8) ? 8 : (flags & 4) ? 4 : (flags & 2) ? 2 : 0;
        if (v >= 32) // (v33's and v34's heads are v32's)
        {
            if (flags & 2) parts.push_back(stream32("x86", last32 == 2));
            if (flags & 4) parts.push_back(stream32("lzma2", last32 == 4));
            if (flags & 8) parts.push_back(stream32("items", last32 == 8));
            if (flags & 16)
            {
                Part32 p;
                p.name = "rope";
                p.form = -1;
                if (last32 == 16) p.sized = false;
                else p.s.packed = get_varint_from(whole, at);
                parts.push_back(p);
            }
        }
        else
        {
            if (flags & 2) text += stream_line("x86", stream());
            if (flags & 4) text += stream_line("lzma2", stream());
            if (flags & 8) text += stream_line("items", stream());
            if (flags & 16)
            {
                const uint64_t n = get_varint_from(whole, at);
                text += stream_line("rope", PackedStream{n, n, 0});
            }
        }
        const std::string_view tree = take(32);
        static const char* hex = "0123456789abcdef";
        std::string tree_hex;
        for (const char c : tree)
        {
            tree_hex += hex[uint8_t(c) >> 4];
            tree_hex += hex[uint8_t(c) & 15];
        }
        std::string body;
        PackedStream ls{};
        std::vector<uint8_t> carried;
        if (flags & 32)
        {
            if (v >= 32)
            {
                // (v32: one chunk's data alone framed again, so the listing is the LZMA2 stream it was.)
                const Part32 p = stream32("listing", false);
                ls = p.s;
                if (ls.dictionary == 0 || ls.bytes > (uint64_t(1) << 32)) throw std::runtime_error("manifest: its listing's sizes do not fit");
                const std::string_view c = take(ls.packed);
                const std::span<const uint8_t> cs(reinterpret_cast<const uint8_t*>(c.data()), c.size());
                if (p.form >= 2) carried = chunk_framed(cs, ls.bytes, p.props);
                else carried.assign(cs.begin(), cs.end());
                ls.packed = carried.size();
            }
            else
            {
                ls = stream();
                if (ls.dictionary == 0 || ls.bytes > (uint64_t(1) << 32)) throw std::runtime_error("manifest: its listing's sizes do not fit");
                const std::string_view c = take(ls.packed);
                carried.assign(c.begin(), c.end());
            }
            const std::vector<uint8_t> b = unpack_stream(carried, ls, false);
            body.assign(b.begin(), b.end());
        }
        else body = std::string(take(get_varint_from(whole, at)));
        if (v >= 20 && !(flags & 0x80)) body = listing_from_bytes(body, v >= 32); // v20: the body in bytes (unless flag 128), read back as its text
        // v32: the parts after the head, their sizes (the last's what is left), each framed again where
        // it is one chunk's data alone; their lines, as v31's head gives them.
        std::string tail;
        size_t from = at;
        if (v >= 32)
        {
            uint64_t known = 0;
            for (const Part32& p : parts)
                if (p.sized)
                {
                    if (p.s.packed > whole.size()) throw std::runtime_error("manifest: its parts are larger than the file");
                    known += p.s.packed;
                }
            if (known > whole.size() - at) throw std::runtime_error("manifest: the file ends before its parts do");
            std::string lines;
            for (Part32& p : parts)
            {
                if (!p.sized) p.s.packed = whole.size() - at - known;
                if (p.s.packed > whole.size() - from) throw std::runtime_error("manifest: the file ends before its parts do");
                const std::string_view piece = whole.substr(from, size_t(p.s.packed));
                from += size_t(p.s.packed);
                if (p.form >= 2)
                {
                    const std::vector<uint8_t> f =
                        chunk_framed(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(piece.data()), piece.size()), p.s.bytes, p.props);
                    tail.append(f.begin(), f.end());
                    p.s.packed = f.size();
                }
                else tail.append(piece);
                if (p.form == -1) p.s = PackedStream{p.s.packed, p.s.packed, 0};
                lines += stream_line(p.name, p.s);
            }
            text += lines;
        }
        // The lines first, then the tree's, then the rest.
        size_t split = 0;
        while (split < body.size() && body.compare(split, 5, "line ") == 0)
        {
            const size_t nl = body.find('\n', split);
            if (nl == std::string::npos) throw std::runtime_error("manifest: its body's last line has no line feed");
            split = nl + 1;
        }
        if (!body.empty() && body.back() != '\n') throw std::runtime_error("manifest: its body's last line has no line feed");
        // (Sized once, and the parts' copy let go as soon as it is in: a .sieve's streams are most of
        // it, so a text grown by appending held two or three copies of them at once; installing and
        // the packer's read-back both come here. The memory pass of 7 November 2026.)
        const std::string mid = body.substr(0, split) + "tree " + tree_hex + "\n" + body.substr(split) + "end\n";
        text.reserve(text.size() + mid.size() + tail.size() + (whole.size() - from));
        text += mid;
        text.append(tail);
        std::string().swap(tail);
        text.append(whole.substr(from));
        if (release) std::vector<uint8_t>().swap(*release); // (`whole` is not read after this)
        Manifest m = parse(text);
        m.binary = true;
        m.body_text = v >= 20 && (flags & 0x80);
        if (flags & 32)
        {
            m.listing_stream = ls;
            m.listing_carried = std::move(carried);
            m.listing_of = listing_body(m);
        }
        return m;
    }
    // v7 with its listing carried as LZMA2: unpacked, and read as the text it is.
    // (v7, v8 and v9 alike: their first line, then "listing ...")
    std::string packed_version;
    for (const char* v : {kCompactManifestVersion, kRopeManifestVersion, kRopeColumnsManifestVersion, kRopeLinesManifestVersion, kRopeGroupsManifestVersion, kTrimmedManifestVersion, kPiecesManifestVersion, kArchivesManifestVersion, kRopeAboveManifestVersion})
        if (whole.substr(0, std::string(v).size() + 9) == std::string(v) + "\nlisting ") packed_version = v;
    if (!packed_version.empty())
    {
        const std::string v7 = packed_version + "\nlisting ";
        const size_t nl = whole.find('\n', v7.size());
        if (nl == std::string_view::npos) throw std::runtime_error("manifest: the last line has no line feed");
        const std::string v(whole.substr(v7.size(), nl - v7.size()));
        unsigned long long packed = 0, bytes = 0, dictionary = 0;
        char extra = 0;
        if (std::sscanf(v.c_str(), "%llu %llu %llu%c", &packed, &bytes, &dictionary, &extra) != 3 || dictionary > 0xFFFFFFFFull || dictionary == 0 ||
            packed > whole.size() - nl - 1 || bytes > (uint64_t(1) << 32))
            throw std::runtime_error("manifest: its listing's line is not three numbers that fit");
        const PackedStream ls{packed, bytes, uint32_t(dictionary)};
        const std::span<const uint8_t> carried(reinterpret_cast<const uint8_t*>(whole.data()) + nl + 1, size_t(packed));
        const std::vector<uint8_t> listing = unpack_stream(carried, ls, false);
        std::string text = packed_version + "\n";
        if (std::string_view(reinterpret_cast<const char*>(listing.data()), listing.size()).substr(0, 8) == "listing ")
            throw std::runtime_error("manifest: a listing inside a listing");
        text.append(listing.begin(), listing.end());
        text.append(whole.substr(nl + 1 + size_t(packed)));
        Manifest m = parse(text);
        m.listing_stream = ls;
        m.listing_carried.assign(carried.begin(), carried.end());
        m.listing_of = m.text();
        return m;
    }
    // Line by line, exactly as text() writes it, up to and including "end"; anything else is
    // refused rather than guessed at. After "end" a v3 manifest has its files' bytes, a v4 its two
    // streams, and the others nothing.
    std::vector<std::string> lines;
    size_t after = std::string_view::npos;
    for (size_t at = 0; at < whole.size();)
    {
        const size_t nl = whole.find('\n', at);
        if (nl == std::string_view::npos) throw std::runtime_error("manifest: the last line has no line feed");
        lines.emplace_back(whole.substr(at, nl - at));
        at = nl + 1;
        if (lines.back() == "end")
        {
            after = at;
            break;
        }
    }
    if (after == std::string_view::npos) throw std::runtime_error("manifest: no 'end'");
    Manifest m;
    auto field = [](const std::string& line, const char* key) {
        const std::string k = std::string(key) + " ";
        if (line.rfind(k, 0) != 0) throw std::runtime_error(std::string("manifest: expected '") + key + "'");
        return line.substr(k.size());
    };
    if (lines.size() < 5) throw std::runtime_error("manifest: too short");
    if (lines[0] == kAddressManifestVersion) m.with_addresses = true;
    else if (lines[0] == kInstallManifestVersion) m.with_contents = true;
    else if (lines[0] == kPackedManifestVersion) m.packed = m.with_contents = true;
    else if (lines[0] == kItemsManifestVersion) m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kMinimalManifestVersion) m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kCompactManifestVersion) m.compact = m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kRopeManifestVersion) m.roped = m.compact = m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kRopeColumnsManifestVersion) m.rope_columns = m.roped = m.compact = m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kRopeLinesManifestVersion)
        m.rope_lines = m.rope_columns = m.roped = m.compact = m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kRopeGroupsManifestVersion)
        m.rope_groups = m.rope_lines = m.rope_columns = m.roped = m.compact = m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kGzipManifestVersion || lines[0] == kGraphManifestVersion || lines[0] == kMoreArchivesManifestVersion ||
             lines[0] == kNewestArchivesManifestVersion || lines[0] == kDeflateManifestVersion || lines[0] == kRarManifestVersion || lines[0] == kRopeTriangleManifestVersion || lines[0] == kMixManifestVersion || lines[0] == kPngManifestVersion || lines[0] == kMix2ManifestVersion || lines[0] == kMix3ManifestVersion || lines[0] == kMix4ManifestVersion || lines[0] == kMixedStreamManifestVersion || lines[0] == kMixGroupsManifestVersion || lines[0] == kSkeletonMembersManifestVersion || lines[0] == kDeltaManifestVersion || lines[0] == kMatchWaysManifestVersion || lines[0] == kGifManifestVersion)
        m.v34 = lines[0] == kGifManifestVersion, m.v33 = lines[0] == kMatchWaysManifestVersion || m.v34, m.v32 = lines[0] == kDeltaManifestVersion || m.v33, m.v31 = lines[0] == kSkeletonMembersManifestVersion || m.v32, m.v30 = lines[0] == kMixGroupsManifestVersion || m.v31, m.v29 = lines[0] == kMixedStreamManifestVersion || m.v30, m.v28 = lines[0] == kMix4ManifestVersion || m.v29, m.v27 = lines[0] == kMix3ManifestVersion || m.v28, m.v26 = lines[0] == kMix2ManifestVersion || m.v27, m.v25 = lines[0] == kPngManifestVersion || m.v26, m.v24 = lines[0] == kMixManifestVersion || m.v25, m.v23 = lines[0] == kRopeTriangleManifestVersion || m.v24, m.v22 = lines[0] == kRarManifestVersion || m.v23, m.v21 = lines[0] == kDeflateManifestVersion || m.v22, m.v20 = lines[0] == kNewestArchivesManifestVersion || m.v21,
        m.more_archives = lines[0] == kMoreArchivesManifestVersion || m.v20, m.remake_gz = m.binary = m.rope_above = m.archives = m.pieces = m.trimmed = m.rope_groups = m.rope_lines = m.rope_columns = m.roped = m.compact =
            m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kRopeAboveManifestVersion)
        m.rope_above = m.archives = m.pieces = m.trimmed = m.rope_groups = m.rope_lines = m.rope_columns = m.roped = m.compact = m.minimal = m.items =
            m.packed = m.with_contents = true;
    else if (lines[0] == kArchivesManifestVersion)
        m.archives = m.pieces = m.trimmed = m.rope_groups = m.rope_lines = m.rope_columns = m.roped = m.compact = m.minimal = m.items = m.packed =
            m.with_contents = true;
    else if (lines[0] == kPiecesManifestVersion)
        m.pieces = m.trimmed = m.rope_groups = m.rope_lines = m.rope_columns = m.roped = m.compact = m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] == kTrimmedManifestVersion)
        m.trimmed = m.rope_groups = m.rope_lines = m.rope_columns = m.roped = m.compact = m.minimal = m.items = m.packed = m.with_contents = true;
    else if (lines[0] != kManifestVersion) throw std::runtime_error("not a sieve manifest (" + lines[0].substr(0, 40) + ")");
    if (m.packed) m.streams.assign(whole.begin() + std::ptrdiff_t(after), whole.end());
    else if (m.with_contents) m.contents.assign(whole.begin() + std::ptrdiff_t(after), whole.end());
    else if (after != whole.size()) throw std::runtime_error("manifest: something after 'end'");
    auto stream_of = [&](const std::string& v, const char* name) {
        unsigned long long packed = 0, bytes = 0, dictionary = 0;
        char extra = 0;
        // v29: the lzma2 stream may be mixed, " mix4 <its parameters>" after its three numbers.
        std::string numbers = v, mixed;
        if (const size_t at = v.find(" mix4 "); at != std::string::npos && m.v29 && std::string(name) == "lzma2")
        {
            numbers = v.substr(0, at);
            mixed = v.substr(at + 6);
        }
        if (std::sscanf(numbers.c_str(), "%llu %llu %llu%c", &packed, &bytes, &dictionary, &extra) != 3 || dictionary > 0xFFFFFFFFull ||
            (!mixed.empty() && dictionary != 0))
            throw std::runtime_error(std::string("manifest: its ") + name + " stream's line is not three numbers");
        return PackedStream{packed, bytes, uint32_t(dictionary), mixed};
    };
    size_t first = 4;
    bool root_given = true;
    if (m.compact)
    {
        // v7: each line in its order, those the rest gives left out.
        first = 1;
        auto next_is = [&](const char* k) { return first < lines.size() && lines[first].rfind(k, 0) == 0; };
        root_given = next_is("root ");
        if (root_given) m.root = lines[first++].substr(5);
        if (next_is("stream x86 ")) m.x86 = stream_of(lines[first++].substr(11), "x86");
        if (next_is("stream lzma2 ")) m.lzma2 = stream_of(lines[first++].substr(13), "lzma2");
        // Only v12 carries the lzma2 stream as it is (dictionary 0); the x86 stream never is.
        if ((m.x86.packed && m.x86.dictionary == 0) ||
            (m.lzma2.packed && m.lzma2.dictionary == 0 && m.lzma2.mixed.empty() && (!m.trimmed || m.lzma2.packed != m.lzma2.bytes)))
            throw std::runtime_error("manifest: a stream carried as it is where its version has none");
        // v12: no items line where there are no items.
        if (m.trimmed && !next_is("stream items ")) m.item_stream = PackedStream{0, 0, 0};
        else m.item_stream = stream_of(field(lines.at(first++), "stream items"), "items");
        if ((m.item_stream.dictionary == 0 && m.item_stream.packed != m.item_stream.bytes) || m.item_stream.packed > m.streams.size())
            throw std::runtime_error("manifest: its items stream's line does not fit what it carries");
        if (m.trimmed && !next_is("stream rope ")) m.roped = false; // v12: no rope line where no file is pulled tight
        if (m.roped)
        {
            // v8: the rope stream, carried as it is (its codes are coded already).
            m.rope_stream = stream_of(field(lines.at(first++), "stream rope"), "rope");
            if (m.rope_stream.dictionary != 0 || m.rope_stream.packed != m.rope_stream.bytes ||
                m.rope_stream.packed > m.streams.size() - m.item_stream.packed) // (items' fit already checked: no wrap)
                throw std::runtime_error("manifest: its rope stream's line does not fit what it carries");
        }
        while (next_is("line "))
        {
            const std::string v = lines[first++].substr(5);
            const size_t a = v.find(' '), b = a == std::string::npos ? a : v.find(' ', a + 1);
            if (b == std::string::npos || v.substr(0, a) != std::to_string(m.lines.size()))
                throw std::runtime_error("manifest: its lines are not numbered from 0 in order");
            const std::string w = v.substr(a + 1, b - a - 1);
            if (w == kCodedPlaces)
            {
                m.line_codings.push_back(w);
                m.line_widths.push_back(0);
            }
            else if (!w.empty() && w.size() <= 9 && w.find_first_not_of("0123456789") == std::string::npos)
            {
                m.line_codings.emplace_back();
                m.line_widths.push_back(uint32_t(std::stoul(w)));
            }
            else throw std::runtime_error("manifest: a line's places are neither a width nor a coding this Sieve knows (" + w + ")");
            m.lines.push_back(v.substr(b + 1));
        }
        m.tree = field(lines.at(first++), "tree");
    }
    else
    {
    m.root = field(lines[1], "root");
    m.files = listed_number(field(lines[2], "files"), "its files line");
    m.bytes = listed_number(field(lines[3], "bytes"), "its bytes line");
    }
    if (m.packed && !m.compact)
    {
        if (lines.size() < 7) throw std::runtime_error("manifest: too short");
        for (const auto& [name, s] : {std::pair<const char*, PackedStream*>{"x86", &m.x86}, {"lzma2", &m.lzma2}})
        {
            const std::string v = field(lines[first++], (std::string("stream ") + name).c_str());
            unsigned long long packed = 0, bytes = 0, dictionary = 0;
            char extra = 0;
            if (std::sscanf(v.c_str(), "%llu %llu %llu%c", &packed, &bytes, &dictionary, &extra) != 3 || dictionary > 0xFFFFFFFFull)
                throw std::runtime_error(std::string("manifest: its ") + name + " stream's line is not three numbers");
            if (packed && dictionary == 0) throw std::runtime_error(std::string("manifest: its ") + name + " stream is carried as it is, which only v12 does");
            *s = PackedStream{packed, bytes, uint32_t(dictionary)};
        }
        // v6: the items stream (its places, raw at dictionary 0, else LZMA2), the last of what
        // follows "end".
        if (m.minimal)
        {
            const std::string v = field(lines[first++], "stream items");
            unsigned long long packed = 0, bytes = 0, dictionary = 0;
            char extra = 0;
            if (std::sscanf(v.c_str(), "%llu %llu %llu%c", &packed, &bytes, &dictionary, &extra) != 3 || dictionary > 0xFFFFFFFFull ||
                (dictionary == 0 && packed != bytes))
                throw std::runtime_error("manifest: its items stream's line is not three numbers");
            m.item_stream = PackedStream{packed, bytes, uint32_t(dictionary)};
            if (packed > m.streams.size()) throw std::runtime_error("manifest: its items stream is longer than what it carries");
        }
        // v5: its lines, in order from 0, and the tree's SHA-256.
        while (m.items && first < lines.size() && lines[first].rfind("line ", 0) == 0)
        {
            const std::string v = lines[first++].substr(5);
            size_t sp = v.find(' ');
            if (sp == std::string::npos || v.substr(0, sp) != std::to_string(m.lines.size()))
                throw std::runtime_error("manifest: its lines are not numbered from 0 in order");
            std::string rest = v.substr(sp + 1);
            if (m.minimal)
            {
                // v6: the bytes a place on the line takes, then the line.
                sp = rest.find(' ');
                const std::string w = rest.substr(0, sp);
                if (sp == std::string::npos || w.empty() || w.size() > 9 || w.find_first_not_of("0123456789") != std::string::npos)
                    throw std::runtime_error("manifest: a line's width is not a number");
                m.line_widths.push_back(uint32_t(std::stoul(w)));
                rest = rest.substr(sp + 1);
            }
            m.lines.push_back(rest);
        }
        if (m.items) m.tree = field(lines[first++], "tree");
    }
    const bool graph_allowed = lines[0] == kGraphManifestVersion || lines[0] == kMoreArchivesManifestVersion || lines[0] == kNewestArchivesManifestVersion ||
                               lines[0] == kDeflateManifestVersion || lines[0] == kRarManifestVersion || lines[0] == kRopeTriangleManifestVersion || lines[0] == kMixManifestVersion || lines[0] == kPngManifestVersion || lines[0] == kMix2ManifestVersion || lines[0] == kMix3ManifestVersion || lines[0] == kMix4ManifestVersion || lines[0] == kMixedStreamManifestVersion || lines[0] == kMixGroupsManifestVersion || lines[0] == kSkeletonMembersManifestVersion || lines[0] == kDeltaManifestVersion || lines[0] == kMatchWaysManifestVersion || lines[0] == kGifManifestVersion;
    const bool graph_needed = lines[0] == kGraphManifestVersion; // (v19's is allowed, not needed)
    for (size_t i = first; i + 1 < lines.size(); ++i)
    {
        if (lines[i].rfind("g\t", 0) == 0)
        {
            // v18: the graph part, the last of the listing.
            if (!graph_allowed) throw std::runtime_error("manifest: a graph part where its version has none");
            m.graph += lines[i].substr(2) + "\n";
            continue;
        }
        if (!m.graph.empty()) throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " after its graph part");
        std::vector<std::string> f;
        for (size_t at = 0;;)
        {
            const size_t tab = lines[i].find('\t', at);
            f.push_back(lines[i].substr(at, tab == std::string::npos ? std::string::npos : tab - at));
            if (tab == std::string::npos) break;
            at = tab + 1;
        }
        if (m.archives && f.size() == 5 && f[0] == "u")
        {
            // v14: an archive carried as its contents.
            Manifest::UnpackedArchive u;
            u.format = f[1];
            if (f[2].empty() || f[2].size() > 19 || f[2].find_first_not_of("0123456789") != std::string::npos)
                throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " is not an archive's line");
            u.size = listed_number(f[2], "an archive's size");
            u.archive = f[3];
            u.folder = f[4];
            // (A RAR made again is written at its path and its folder emptied: both inside.)
            if (leaves_folder(u.archive) || leaves_folder(u.folder))
                throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " names an archive outside the folder being installed");
            m.unpacked.push_back(u);
            continue;
        }
        // v22: how the RAR just named is made again, and its members.
        auto number = [&](const std::string& t) -> std::optional<int64_t> {
            if (t == "-") return std::nullopt;
            const bool neg = !t.empty() && t[0] == '-';
            const std::string d = neg ? t.substr(1) : t;
            if (d.empty() || d.size() > 19 || d.find_first_not_of("0123456789") != std::string::npos || (d.size() == 19 && d > "9223372036854775807"))
                throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " has a number that is not one");
            return neg ? -std::stoll(d) : std::stoll(d);
        };
        if (m.v22 && f.size() == 6 && f[0] == "ur")
        {
            if (m.unpacked.empty() || !m.unpacked.back().program.empty() || m.unpacked.back().format != "rar" || f[1] != "rar" ||
                (f[4] != "top" && f[4] != "list") || f[3].size() != 64)
                throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " is not a RAR's recipe");
            // Its switches go to rar on installing: only those Sieve itself writes.
            if (!rar::switches_known(f[5]))
                throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " gives rar switches Sieve does not write (" + f[5] + ")");
            Manifest::UnpackedArchive& u = m.unpacked.back();
            u.program = f[1];
            u.program_version = f[2];
            u.sha256 = f[3];
            u.how = f[4];
            u.switches = f[5];
            continue;
        }
        if (m.v22 && f.size() == 7 && f[0] == "um")
        {
            if (m.unpacked.empty() || m.unpacked.back().program.empty() || (f[1] != "f" && f[1] != "d") || f[6].empty())
                throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " is not a RAR's member");
            rar::Member mb;
            mb.dir = f[1] == "d";
            const auto attr = number(f[2]);
            if (!attr || *attr < 0) throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " has no attributes");
            mb.attributes = uint64_t(*attr);
            mb.mtime = number(f[3]);
            mb.ctime = number(f[4]);
            mb.atime = number(f[5]);
            mb.path = f[6];
            // (Its times are set, and it is removed once the RAR is made again: inside its folder.)
            if (leaves_folder(mb.path)) throw std::runtime_error("manifest: refused path " + shown(mb.path));
            m.unpacked.back().members.push_back(std::move(mb));
            continue;
        }
        ManifestEntry e;
        if (f.size() == 2 && f[0] == "d")
        {
            e.dir = true;
            e.path = f[1];
        }
        else if (m.compact && f.size() == 3 && f[0] == "i" && !f[1].empty() && f[1].size() <= 9 && f[1].find_first_not_of("0123456789") == std::string::npos)
        {
            // v7: an item, its size and SHA-256 those of what is made (the tree's checks it).
            e.size = kSizeAsMade;
            e.sha256 = "-";
            e.way = "item " + f[1];
            e.path = f[2];
        }
        else if (m.compact && f[0] == "f" && f.size() == 4)
        {
            // v7: a file without its own SHA-256 (the tree's covers it).
            e.size = listed_number(f[1], "a file's size");
            e.sha256 = "-";
            e.way = f[2];
            e.path = f[3];
            const bool gz = m.remake_gz && e.way.rfind("gz ", 0) == 0;
            const bool bz2 = m.more_archives && e.way.rfind("bz2 ", 0) == 0, zst = m.more_archives && e.way.rfind("zst ", 0) == 0;
            const bool lz4 = m.v20 && e.way.rfind("lz4 ", 0) == 0, br = m.v20 && e.way.rfind("br ", 0) == 0,
                       lzma = m.v20 && e.way.rfind("lzma ", 0) == 0;
            const bool sk = m.v21 && e.way.rfind("sk ", 0) == 0;
            const bool stb = m.v25 && e.way.rfind("stb ", 0) == 0;
            const bool skm = m.v31 && e.way.rfind("skm ", 0) == 0;
            const bool jbr = m.v32 && e.way.rfind("jbr ", 0) == 0; // v32: "jbr <form size> <way>"
            const bool pngr = m.v32 && e.way.rfind("pngr ", 0) == 0; // v32: "pngr <filter> <strategy> <split> <head size> <inner size> <way>"
            const bool skr = m.v32 && e.way.rfind("skr ", 0) == 0; // v32: "skr <skeleton size> <row bytes> <pixel bytes> <rows> <inner size> <way>"
            const bool spn = m.v33 && e.way.rfind("spn ", 0) == 0; // v33 draft: "spn <members> <skeleton size> <way>"
            const bool gif = m.v34 && e.way.rfind("gif ", 0) == 0; // v34: "gif <sub-block size> <skeleton size> <inner size> <way>"
            const bool flac = m.v34 && e.way.rfind("flac ", 0) == 0; // v34: "flac <skeleton size> <inner size> <way>"
            const bool tiff = m.v34 && e.way.rfind("tiff ", 0) == 0; // v34: "tiff <skeleton size> <inner size> <way>"
            const bool pcx = m.v34 && e.way.rfind("pcx ", 0) == 0; // v34: "pcx <skeleton size> <inner size> <way>"
            const bool pmp = m.v34 && e.way.rfind("pmp ", 0) == 0; // v34: "pmp <inner size> <way>"
            if ((m.archives && e.way.rfind("xz ", 0) == 0) || gz || bz2 || zst || lz4 || br || lzma || sk || stb || skm || jbr || pngr || skr || spn || gif || flac || tiff || pcx || pmp)
            {
                // v14: "xz <preset> <check> <inner size> <way>"; v17: "gz <level> <memory level>
                // <header> <inner size> <way>"; v19: "bz2 <block size> <inner size> <way>", "zst
                // <version> <level> <checksum> <content size> <inner size> <way>": the recipe, then
                // the inner way.
                // v20: "lz4 <level> <block size> <linked> <block checksum> <content checksum> <content
                // size> <inner size> <way>", "br <quality> <window> <inner size> <way>", "lzma <preset>
                // <inner size> <way>".
                // v21: "sk <skeleton size> <inner size> <way>". v25: "stb <level> <filter> <width>
                // <height> <components> <inner size> <way>". v31: "skm <members> <skeleton size> <way>".
                const int words = gz ? 5 : bz2 ? 3 : zst ? 6 : lz4 ? 8 : br ? 4 : lzma ? 3 : sk ? 3 : stb ? 7 : skm ? 3 : jbr ? 2 : pngr ? 6 : skr ? 6 : spn ? 3 : flac ? 3 : tiff ? 3 : pcx ? 3 : pmp ? 2 : 4; // (4: xz's, and v34 gif's)
                size_t at = 0;
                for (int k = 0; k < words && at != std::string::npos; ++k) at = e.way.find(' ', at + 1);
                if (at == std::string::npos) throw std::runtime_error("manifest: " + e.path + "'s way has no inner way");
                e.remake = e.way.substr(0, at);
                e.way = e.way.substr(at + 1);
            }
        }
        else if (f[0] == "f" && f.size() == (m.with_addresses || m.packed ? 5u : 4u))
        {
            e.size = listed_number(f[1], "a file's size");
            e.sha256 = f[2];
            if (m.with_addresses) e.address = f[3];
            if (m.packed) e.way = f[3];
            e.path = f.back();
        }
        else throw std::runtime_error("manifest: line " + std::to_string(i + 1) + " is not an entry");
        // Nothing may point outside the folder being installed.
        if (leaves_folder(e.path)) throw std::runtime_error("manifest: refused path " + shown(e.path));
        m.entries.push_back(std::move(e));
    }
    // One entry a path: a second, or a file and a folder of one name, is refused, as the oracle
    // refuses it (9 November 2026, review: the second was written over the first).
    {
        std::unordered_set<std::string> seen;
        for (const ManifestEntry& e : m.entries)
        {
            const std::string key = !e.path.empty() && e.path.back() == '/' ? e.path.substr(0, e.path.size() - 1) : e.path;
            if (!seen.insert(key).second) throw std::runtime_error("manifest: " + shown(e.path) + " is listed twice");
        }
    }
    // SPECIFICATIONS §12.1 and §12.2: entries sorted by their paths' bytes, as the oracle checks it
    // (review of 9 November 2026: C++ installed a listing out of order that the oracle refused), but
    // for two that keep an archive's own order and are left out of it: an archive's or a text's
    // members (v31's "skm", v33's "spn": the files under its path), and the contents of an archive
    // carried as its contents (the entries under its folder; where the archive was the whole of what
    // was read, its contents are the whole listing, and nothing is left to check).
    {
        std::unordered_set<std::string> owners;
        for (const ManifestEntry& e : m.entries)
            if (e.remake.rfind("skm ", 0) == 0 || e.remake.rfind("spn ", 0) == 0) owners.insert(e.path);
        std::unordered_set<std::string> held;
        for (const auto& u : m.unpacked) held.insert(u.folder);
        // (A folder of contents with no entry under it: the archive was the whole of what was read.)
        std::unordered_set<std::string> held_seen;
        if (!held.empty())
            for (const ManifestEntry& e : m.entries)
                for (size_t slash = e.path.find('/'); slash != std::string::npos; slash = e.path.find('/', slash + 1))
                    if (const auto it = held.find(e.path.substr(0, slash)); it != held.end()) held_seen.insert(*it);
        const bool whole = held_seen.size() < held.size();
        const std::string* last = nullptr;
        if (!whole)
            for (const ManifestEntry& e : m.entries)
            {
                if (under_any(e.path, owners) || under_any(e.path, held)) continue;
                if (last && *last > e.path) throw std::runtime_error("manifest: entries out of order: " + shown(e.path) + " after " + shown(*last));
                last = &e.path;
            }
    }
    if (graph_needed && m.graph.empty()) throw std::runtime_error("manifest: v18 without its graph part");
    if (m.minimal)
    {
        // v6: every item's place from the items stream, in the listing's order, back into its way
        // as v5 writes it, so that what follows is v5's unpacking.
        if (m.roped)
        {
            m.rope_carried.assign(m.streams.end() - std::ptrdiff_t(m.rope_stream.packed), m.streams.end());
            m.streams.resize(m.streams.size() - size_t(m.rope_stream.packed));
        }
        m.items_carried.assign(m.streams.end() - std::ptrdiff_t(m.item_stream.packed), m.streams.end());
        m.streams.resize(m.streams.size() - size_t(m.item_stream.packed));
        const std::vector<uint8_t> places = m.item_stream.dictionary == 0 ? m.items_carried : unpack_stream(m.items_carried, m.item_stream, false);
        if (places.size() != m.item_stream.bytes) throw std::runtime_error("manifest: its items stream is not the size its line says");
        size_t at = 0;
        for (ManifestEntry& e : m.entries)
        {
            if (e.dir || e.way.rfind("item ", 0) != 0) continue;
            if (e.way.find(' ', 5) != std::string::npos) throw std::runtime_error("manifest: " + e.path + "'s way is not 'item K'");
            const size_t k = item_line_of(e, m.lines.size());
            if (m.compact && !m.line_codings.at(k).empty())
            {
                // v7: a coded place, a varint of its length first.
                uint64_t n = 0;
                if (sieve::read_varint(std::span<const uint8_t>(places.data(), places.size()), at, n, 9) != sieve::VarintFault::none)
                    throw std::runtime_error("the installer's items stream ends before " + e.path + " or is not written as Sieve writes it");
                if (places.size() - at < n) throw std::runtime_error("the installer's items stream ends before " + e.path);
                static const char hx[] = "0123456789abcdef";
                std::string code = " h";
                for (uint64_t i = 0; i < n; ++i) code += {hx[places[at + i] >> 4], hx[places[at + i] & 15]};
                e.way += code;
                at += size_t(n);
                continue;
            }
            const uint32_t width = m.line_widths.at(k);
            if (places.size() - at < width) throw std::runtime_error("the installer's items stream ends before " + e.path);
            e.way += " " + hex_place(places.data() + at, width);
            at += width;
        }
        if (at != places.size()) throw std::runtime_error("manifest: its items stream holds more than its items");
    }
    if (m.compact)
    {
        // v7: one file with no root is named as the root; the files and their bytes are counted.
        if (!root_given)
        {
            if (m.entries.size() != 1 || m.entries[0].dir) throw std::runtime_error("manifest: no root, and not one file");
            m.root = m.entries[0].path;
        }
    }
    // The root names the folder made where the installer is pointed (sieve-install, the File
    // Locator): an absolute one, or one climbing out (".."), would put it somewhere else.
    if (!m.root.empty() && leaves_folder(m.root)) throw std::runtime_error("manifest: refused root " + shown(m.root));
    // v31: each archive made again from its skeleton and its members: those listed under its own
    // path ("<archive>/<n>"), as many as its recipe says, files and nothing more.
    // v33 draft: a text's spans of binary written as text the same ("spn <members> <skeleton size>").
    if (m.v31)
    {
        std::unordered_set<std::string> owners;
        for (const ManifestEntry& a : m.entries)
            if (a.remake.rfind("skm ", 0) == 0 || (m.v33 && a.remake.rfind("spn ", 0) == 0)) owners.insert(a.path);
        const std::unordered_map<std::string, std::vector<size_t>> members_under =
            under_each(owners, m.entries.size(), [&](size_t k) -> const std::string& { return m.entries[k].path; });
        for (const ManifestEntry& a : m.entries)
        {
            const bool spn = m.v33 && a.remake.rfind("spn ", 0) == 0;
            if (a.remake.rfind("skm ", 0) != 0 && !spn) continue;
            const std::string n = a.remake.substr(4, a.remake.find(' ', 4) - 4);
            if (n.empty() || n.size() > 9 || n.find_first_not_of("0123456789") != std::string::npos)
                throw std::runtime_error("manifest: " + a.path + "'s members are not counted as Sieve counts them");
            size_t found = 0;
            static const std::vector<size_t> none;
            const auto members = members_under.find(a.path);
            for (const size_t k : members == members_under.end() ? none : members->second)
            {
                ManifestEntry& e = m.entries[k];
                // (A member of a text's spans may be a JPEG carried as its brunsli form: the one
                // recipe a member has. v34: an archive's or a PDF's member too; and an archive's
                // member may be sound by a way that gives it back exactly, "flac" or "pmp", 9 November
                // 2026: made again first, as every recipe is, before the archive is made from it.)
                const bool member_recipe = e.remake.rfind("jbr ", 0) == 0 ? (spn || m.v34)
                                                                          : !spn && m.v34 && (e.remake.rfind("flac ", 0) == 0 || e.remake.rfind("pmp ", 0) == 0);
                if (e.dir || e.member || (!e.remake.empty() && !member_recipe))
                    throw std::runtime_error("manifest: " + e.path + " is not a member as Sieve writes one");
                e.member = true;
                ++found;
            }
            if (found != listed_number(n, "an archive's count of members")) throw std::runtime_error("manifest: " + a.path + " does not list the members its recipe counts");
        }
    }
    if (t_listing_only) return m; // (the listing alone: nothing decoded, nothing checked against it)
    if (m.packed) m.contents = unpack_v4(m); // every file's bytes, each by its way
    if (m.compact)
    {
        m.files = 0;
        m.bytes = 0;
        for (const ManifestEntry& e : m.entries)
            if (!e.dir)
            {
                ++m.files;
                m.bytes += e.size;
            }
    }
    if (m.items && tree_sha256(m) != m.tree) throw std::runtime_error("these Sieve instructions do not give the tree they were made from (its SHA-256 differs)");
    if (m.with_contents)
    {
        uint64_t sum = 0;
        for (const ManifestEntry& e : m.entries) sum += e.dir ? 0 : e.size;
        if (sum != m.bytes || m.contents.size() != m.bytes)
            throw std::runtime_error("manifest: its files' bytes are not the size its lines add up to");
    }
    return m;
}

std::string tree_sha256(const Manifest& m)
{
    Sha256 h;
    size_t at = 0;
    for (const ManifestEntry& e : m.entries)
    {
        if (e.dir) continue;
        if (m.contents.size() - at < e.size) throw std::runtime_error("manifest: its files' bytes end before " + e.path);
        const std::span<const uint8_t> bytes(m.contents.data() + at, size_t(e.size)); // (where it lies: not copied)
        at += size_t(e.size);
        if (e.member) continue; // v31: a piece of an archive, not a file of the tree
        Sha256 own;
        own.update(bytes);
        h.update(e.path + "\n" + Sha256::hex(own.finish()) + "\n");
    }
    return Sha256::hex(h.finish());
}

void set_item_maker(ItemMaker maker) { item_maker() = std::move(maker); }
void set_remaker(Remaker r) { remaker() = std::move(r); }

// (Nested limits keep the tighter; the one before comes back when this one ends.)
DecodeLimit::DecodeLimit(uint64_t bytes) : before_(g_decode_limit)
{
    if (bytes && (!g_decode_limit || bytes < g_decode_limit)) g_decode_limit = bytes;
}
DecodeLimit::~DecodeLimit() { g_decode_limit = before_; }

MixWords& mix_words_hook()
{
    static MixWords f;
    return f;
}
void set_mix_words(MixWords words) { mix_words_hook() = std::move(words); }
const MixWords& mix_words() { return mix_words_hook(); }
bool has_item_maker() { return bool(item_maker()); }

BigUint read_address_file(const fs::path& file, bool hex)
{
    const auto bytes = read_file_bytes(file);
    if (hex)
    {
        std::string h(bytes.begin(), bytes.end());
        h.erase(std::remove_if(h.begin(), h.end(), [](char c) { return c == '\n' || c == '\r' || c == ' '; }), h.end());
        return h.empty() ? BigUint() : BigUint::from_hex(h);
    }
    return address_of_raw(bytes);
}

BigUint address_of_raw(const std::vector<uint8_t>& bytes)
{
    static constexpr char kHex[] = "0123456789abcdef";
    std::string h;
    h.reserve(bytes.size() * 2);
    for (uint8_t b : bytes)
    {
        h += kHex[b >> 4];
        h += kHex[b & 15];
    }
    return h.empty() ? BigUint() : BigUint::from_hex(h);
}

std::vector<uint8_t> raw_of_file(std::vector<uint8_t> file)
{
    unsigned carry = 0;
    for (size_t k = file.size(); k-- > 0;)
    {
        const unsigned v = unsigned(file[k]) + 1 + carry;
        file[k] = uint8_t(v);
        carry = v >> 8;
    }
    if (carry) file.insert(file.begin(), 1);
    return file;
}

std::vector<uint8_t> file_of_raw(std::vector<uint8_t> raw)
{
    // (Leading zero bytes add nothing to the number.)
    size_t lead = 0;
    while (lead < raw.size() && raw[lead] == 0) ++lead;
    if (lead) raw.erase(raw.begin(), raw.begin() + std::ptrdiff_t(lead));
    const size_t n = raw.size();
    if (n == 0) return raw; // 0: the empty file
    // The file's length L: the most with 0101...01 (L of them) no more than the number. With n
    // bytes and the first not 0, that is n where the bytes are at least n 01s, else n - 1.
    size_t i = 0;
    while (i < n && raw[i] == 1) ++i;
    const size_t L = (i == n || raw[i] > 1) ? n : n - 1;
    int borrow = 0;
    for (size_t k = n; k-- > 0;)
    {
        const int v = int(raw[k]) - (k >= n - L ? 1 : 0) - borrow;
        borrow = v < 0;
        raw[k] = uint8_t(v + (borrow ? 256 : 0));
    }
    // (No borrow is left, the number being at least the L 01s; and with L = n - 1 what is left
    // is below 256^L, so its first byte is now 0.)
    if (L < n) raw.erase(raw.begin());
    return raw;
}

size_t raw_hex_digits(const std::vector<uint8_t>& raw)
{
    size_t lead = 0;
    while (lead < raw.size() && raw[lead] == 0) ++lead;
    if (lead == raw.size()) return 1;
    return (raw.size() - lead) * 2 - (raw[lead] < 16 ? 1 : 0);
}

RawSummary raw_summary(const std::vector<uint8_t>& file, size_t each)
{
    static constexpr char kHex[] = "0123456789abcdef";
    RawSummary out;
    const size_t n = file.size();
    if (n == 0) return out; // 0: no bytes, one hex digit
    auto hex_of = [](const std::vector<uint8_t>& b, bool strip) {
        std::string h;
        for (size_t k = 0; k < b.size(); ++k)
        {
            if (!(strip && k == 0 && b[k] < 16)) h += kHex[b[k] >> 4];
            h += kHex[b[k] & 15];
        }
        return h;
    };
    if (n <= each + 4)
    {
        const std::vector<uint8_t> raw = raw_of_file(file);
        out.bytes = raw.size();
        out.hex = hex_of(raw, true);
        out.hex_digits = out.hex.size();
        if (out.hex.size() > 2 * each + 3) out.hex = out.hex.substr(0, each) + "..." + out.hex.substr(out.hex.size() - each);
        return out;
    }
    // One pass from the end, as raw_of_file adds: each byte plus 1 and the carry; only the first
    // and last few bytes kept.
    const size_t head = each / 2 + 2, tail = each / 2 + 2;
    std::vector<uint8_t> first(head), last(tail);
    unsigned carry = 0;
    for (size_t k = n; k-- > 0;)
    {
        const unsigned v = unsigned(file[k]) + 1 + carry;
        if (k < head) first[k] = uint8_t(v);
        if (k >= n - tail) last[k - (n - tail)] = uint8_t(v);
        carry = v >> 8;
    }
    if (carry) first.insert(first.begin(), 1);
    out.bytes = n + carry;
    out.hex_digits = size_t(out.bytes) * 2 - (first[0] < 16 ? 1 : 0);
    const std::string h = hex_of(first, true), t = hex_of(last, false);
    out.hex = h.substr(0, each) + "..." + t.substr(t.size() - each);
    return out;
}

// A file written: closed, and only then checked, since a small file's bytes reach the disk only as
// it closes (a disk full was otherwise "written", empty or cut short, and the command said so);
// where it failed, what was written is taken away again.
static void finish_writing(std::ofstream& out, const fs::path& file)
{
    out.close();
    if (out) return;
    std::error_code ec;
    fs::remove(file, ec);
    throw std::runtime_error("cannot write " + file.generic_string());
}

void write_raw_address_file(const fs::path& file, const std::vector<uint8_t>& raw, bool hex)
{
    size_t lead = 0;
    while (lead < raw.size() && raw[lead] == 0) ++lead;
    std::ofstream out(file, std::ios::binary);
    if (hex)
    {
        static constexpr char kHex[] = "0123456789abcdef";
        std::string h;
        h.reserve((raw.size() - lead) * 2 + 1);
        for (size_t k = lead; k < raw.size(); ++k)
        {
            if (!(k == lead && raw[k] < 16)) h += kHex[raw[k] >> 4];
            h += kHex[raw[k] & 15];
        }
        out << (h.empty() ? std::string("0") : h) << "\n";
    }
    else out.write(reinterpret_cast<const char*>(raw.data() + lead), std::streamsize(raw.size() - lead));
    finish_writing(out, file);
}

fs::path own_executable(const char* argv0)
{
#ifdef _WIN32
    std::wstring w(1024, L'\0');
    for (;;)
    {
        const DWORD n = GetModuleFileNameW(nullptr, w.data(), DWORD(w.size()));
        if (n == 0) break;
        if (n < w.size())
        {
            w.resize(n);
            return fs::path(w);
        }
        w.resize(w.size() * 2);
    }
#else
    std::error_code ec;
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) return self;
#endif
    return fs::absolute(fs::path(argv0 ? argv0 : ""));
}

std::optional<fs::path> installer_program_beside(const fs::path& dir)
{
    // Beside the caller (a build folder, or sieve in tools\), else in the tools folder beside it
    // (the hallway, at the top of an installation).
    for (const fs::path& d : {dir, dir / "tools"})
        for (const char* name : {"sieve-install.exe", "sieve-install"})
        {
            std::error_code ec;
            if (fs::is_regular_file(d / name, ec)) return d / name;
        }
    return std::nullopt;
}

namespace {

constexpr size_t kMagic = sizeof(kAttachedMagic) - 1, kTrailer = 8 + kMagic;
constexpr size_t kDictMagic = sizeof(kCarriedDictionariesMagic) - 1, kDictTrailer = 8 + kDictMagic;
constexpr size_t kFolderMagic = sizeof(kOffersFolderMagic) - 1;

// Where each part of a program lies: the program itself [0, program_end), the folder it offers
// [folder_at, folder_at + folder_size) and the dictionaries it carries [dicts_at, dicts_at +
// dicts_size) (none: size 0), and the installer [installer_at, installer_at + installer_size)
// (none: program_end is the file's whole length).
struct Parts
{
    uint64_t program_end = 0, folder_at = 0, folder_size = 0, dicts_at = 0, dicts_size = 0, installer_at = 0, installer_size = 0;
};

// The folder written with '/' between its parts, whichever the maker typed (\\ on Windows).
std::string normal_folder(std::string s)
{
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

uint64_t length_before(const std::vector<uint8_t>& f, uint64_t end, size_t magic_size, const char* magic, uint64_t* n)
{
    // (the 8-byte length and the mark that end at `end`, if they are there: the length, else none)
    *n = 0;
    if (end < 8 + magic_size || std::memcmp(f.data() + end - magic_size, magic, magic_size) != 0) return end;
    for (int i = 7; i >= 0; --i) *n = *n << 8 | f[size_t(end - magic_size - 8) + size_t(i)];
    if (*n > end - 8 - magic_size) throw std::runtime_error("the installer attached to the program is damaged (its length is wrong)");
    return end - 8 - magic_size - *n;
}

Parts parts_of(const std::vector<uint8_t>& f)
{
    Parts p;
    p.installer_at = length_before(f, f.size(), kMagic, kAttachedMagic, &p.installer_size);
    p.program_end = p.installer_at;
    if (p.installer_size == 0 && p.installer_at == f.size()) return p; // (nothing attached)
    p.dicts_at = length_before(f, p.installer_at, kDictMagic, kCarriedDictionariesMagic, &p.dicts_size);
    p.folder_at = length_before(f, p.dicts_at, kFolderMagic, kOffersFolderMagic, &p.folder_size);
    p.program_end = p.folder_at;
    return p;
}

// Where the program itself ends: its whole length, or where what is attached to it begins.
uint64_t program_length(const std::vector<uint8_t>& f) { return parts_of(f).program_end; }

void write_program(const fs::path& program, std::span<const uint8_t> raw, const std::vector<uint8_t>& dictionaries, const fs::path& out,
                   const std::string& folder)
{
    if (!folder.empty())
        if (const auto why = offered_folder_problem(folder)) throw std::invalid_argument("the folder to offer, " + folder + ": " + *why);
    const auto p = read_file_bytes(program);
    const uint64_t length = program_length(p);
    {
        std::ofstream o(out, std::ios::binary);
        o.write(reinterpret_cast<const char*>(p.data()), std::streamsize(length));
        auto with_length = [&](std::span<const uint8_t> part, const char* magic, size_t magic_size) {
            o.write(reinterpret_cast<const char*>(part.data()), std::streamsize(part.size()));
            uint64_t n = part.size();
            for (int i = 0; i < 8; ++i, n >>= 8) o.put(char(n & 0xFF));
            o.write(magic, std::streamsize(magic_size));
        };
        if (!folder.empty())
        {
            const std::string block = "sieve-folder-v1\n" + normal_folder(folder) + "\n";
            with_length(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(block.data()), block.size()), kOffersFolderMagic, kFolderMagic);
        }
        if (!dictionaries.empty()) with_length(dictionaries, kCarriedDictionariesMagic, kDictMagic);
        with_length(raw, kAttachedMagic, kMagic);
        finish_writing(o, out);
    }
    // Runnable where that is a permission (it is not on Windows, where .exe says so).
    std::error_code ec;
    fs::permissions(out, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
}

} // namespace

void write_installer_program(const fs::path& program, const BigUint& address, const fs::path& out, const std::vector<uint8_t>& dictionaries,
                             const std::string& folder)
{
    std::vector<uint8_t> raw;
    if (!address.is_zero())
    {
        std::string h = address.to_hex();
        if (h.size() % 2) h.insert(h.begin(), '0');
        auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
        raw.resize(h.size() / 2);
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = uint8_t(nib(h[2 * i]) << 4 | nib(h[2 * i + 1]));
    }
    write_program(program, raw, dictionaries, out, folder);
}

void write_installer_program(const fs::path& program, const std::vector<uint8_t>& raw_in, const fs::path& out, const std::vector<uint8_t>& dictionaries,
                             const std::string& folder)
{
    size_t lead = 0; // (as the number's bytes: no leading zero bytes)
    while (lead < raw_in.size() && raw_in[lead] == 0) ++lead;
    write_program(program, std::span<const uint8_t>(raw_in).subspan(lead), dictionaries, out, folder);
}

std::optional<std::vector<uint8_t>> attached_raw(const fs::path& program)
{
    std::error_code ec;
    if (!fs::is_regular_file(program, ec) || !has_attached(program)) return std::nullopt;
    auto f = read_file_bytes(program);
    const Parts p = parts_of(f);
    if (p.installer_at == f.size()) return std::nullopt;
    f.resize(size_t(p.installer_at + p.installer_size)); // (the trailer off the end, then the program off the front)
    f.erase(f.begin(), f.begin() + std::ptrdiff_t(p.installer_at));
    return f;
}

bool has_attached(const fs::path& program)
{
    std::error_code ec;
    const uint64_t size = fs::file_size(program, ec);
    if (ec || size < kTrailer) return false;
    std::ifstream in(program, std::ios::binary);
    in.seekg(std::streamoff(size - kMagic));
    char tail[kMagic] = {};
    in.read(tail, std::streamsize(kMagic));
    return in.gcount() == std::streamsize(kMagic) && std::memcmp(tail, kAttachedMagic, kMagic) == 0;
}

std::optional<BigUint> attached_address(const fs::path& program)
{
    std::error_code ec;
    if (!fs::is_regular_file(program, ec)) return std::nullopt;
    const auto f = read_file_bytes(program);
    const Parts p = parts_of(f);
    if (p.installer_at == f.size()) return std::nullopt; // nothing attached
    return address_of_raw(std::vector<uint8_t>(f.begin() + std::ptrdiff_t(p.installer_at), f.begin() + std::ptrdiff_t(p.installer_at + p.installer_size)));
}

std::vector<CarriedFile> carried_dictionaries(const fs::path& program)
{
    std::error_code ec;
    if (!fs::is_regular_file(program, ec) || !has_attached(program)) return {};
    const auto f = read_file_bytes(program);
    const Parts p = parts_of(f);
    if (p.dicts_size == 0) return {};
    return unpack_dictionaries(std::span<const uint8_t>(f).subspan(size_t(p.dicts_at), size_t(p.dicts_size)));
}

std::string rar_remake_warning(const Manifest& m)
{
    std::string which;
    size_t n = 0;
    for (const Manifest::UnpackedArchive& u : m.unpacked)
        if (!u.program.empty())
        {
            if (n < 5) which += (which.empty() ? "" : ", ") + u.archive + " (" + u.program_version + ")";
            ++n;
        }
    if (n == 0) return {};
    if (n > 5) which += " and " + std::to_string(n - 5) + " more";
    return std::string(n == 1 ? "A RAR here is" : std::to_string(n) + " RARs here are") + " carried as its files and made again on installing by rar: " + which +
           ". It comes back byte for byte only where the installing machine has rar at that version; elsewhere its files are installed in its place, "
           "and the install says so. Untick Archive and compressed formats: temporary to carry it as it is instead.";
}

std::string changed_files_warning(const Manifest& m)
{
    std::vector<std::string> archives;
    for (const Manifest::UnpackedArchive& u : m.unpacked)
        if (u.program.empty()) archives.push_back(u.archive + " (as " + u.folder + ")");
    auto list = [](const std::vector<std::string>& v) {
        std::string t;
        for (size_t k = 0; k < v.size() && k < 5; ++k) t += (k ? ", " : "") + v[k];
        if (v.size() > 5) t += " and " + std::to_string(v.size() - 5) + " more";
        return t;
    };
    std::string w;
    if (!archives.empty())
        w += archives.size() == 1 ? "An archive or compressed file here is carried as what it holds, and installing gives that in its place, not the file itself: " + list(archives) +
                                        ". An installer or anything that reads such a file will not work from what is installed."
                                  : std::to_string(archives.size()) +
                                        " archives or compressed files here are carried as what they hold, and installing gives that in their place, not the files themselves: " +
                                        list(archives) + ". An installer or anything that reads such files will not work from what is installed.";
    // (Sound as FLAC's entries say "path (as name.flac)"; the pictures re-saved are their paths)
    std::vector<std::string> pictures, sounds;
    for (const std::string& c : m.changed_on_packing) (c.find(" (as ") != std::string::npos || c.find(" (re-coded)") != std::string::npos ? sounds : pictures).push_back(c);
    if (!pictures.empty())
        w += std::string(w.empty() ? "" : " ") + (pictures.size() == 1 ? "A picture here is" : std::to_string(pictures.size()) + " pictures here are") +
             (pictures.size() == 1 ? " installed re-saved, the same picture in other bytes: " : " installed re-saved, the same pictures in other bytes: ") + list(pictures) + ".";
    if (!sounds.empty())
        w += std::string(w.empty() ? "" : " ") + (sounds.size() == 1 ? "A file of sound here is" : std::to_string(sounds.size()) + " files of sound here are") +
             " installed as .flac (or a FLAC re-coded), the same samples in other bytes (a WAV's or AIFF's other chunks left out, its tags kept as Vorbis comments, as a FLAC's, WavPack's, Monkey's Audio's, TTA's or ALAC's are): " + list(sounds) +
             ". Set Sound as FLAC to Temporary (--sound-temporary) to install them as they are.";
    if (!archives.empty() || !pictures.empty()) w += " Untick Archive and compressed formats: permanent (--compressed-permanent) to install every file as it is.";
    return w;
}

std::optional<std::string> offered_folder_problem(const std::string& spec)
{
    // A known place, then the folders under it: never a path of its own (C:\..., /...), never
    // above the place (..), and no name Windows cannot hold, whoever made it and wherever it runs.
    const std::string s = normal_folder(spec);
    if (s.empty()) return std::string("it is empty");
    if (s.size() > 512) return std::string("it is longer than 512 bytes");
    std::vector<std::string> parts;
    for (size_t at = 0; at <= s.size();)
    {
        size_t e = s.find('/', at);
        if (e == std::string::npos) e = s.size();
        parts.push_back(s.substr(at, e - at));
        at = e + 1;
    }
    std::string base = parts[0];
    for (char& c : base)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    if (base != "documents" && base != "desktop" && base != "downloads" && base != "home")
        return "it begins with " + (parts[0].empty() ? std::string("a separator") : parts[0]) +
               ", not one of Documents, Desktop, Downloads or Home (the folder is written under one of them)";
    if (parts.size() < 2) return std::string("it names no folder under ") + parts[0];
    if (parts.size() > 17) return std::string("it is more than 16 folders deep");
    std::string under;
    for (size_t i = 1; i < parts.size(); ++i)
    {
        if (parts[i].empty()) return std::string("it has an empty folder name (two separators together, or one at the end)");
        if (parts[i] == "." || parts[i] == "..") return std::string("it has . or .. in it");
        under += (under.empty() ? "" : "/") + parts[i];
    }
    if (const auto bad = name_windows_cannot_hold({under})) return "it is a name Windows cannot hold (" + bad->second + ")";
    return std::nullopt;
}

std::optional<std::pair<std::string, std::string>> offered_folder(const fs::path& program)
{
    std::error_code ec;
    if (!fs::is_regular_file(program, ec) || !has_attached(program)) return std::nullopt;
    const auto f = read_file_bytes(program);
    const Parts p = parts_of(f);
    if (p.folder_size == 0 || p.folder_size > 1024) return std::nullopt;
    const std::string block(reinterpret_cast<const char*>(f.data() + p.folder_at), size_t(p.folder_size));
    const std::string head = "sieve-folder-v1\n";
    if (block.rfind(head, 0) != 0 || block.back() != '\n') return std::nullopt;
    // (in the form it was checked in: Desktop\\Foo is Desktop/Foo; review, 6 November 2026)
    const std::string spec = normal_folder(block.substr(head.size(), block.size() - head.size() - 1));
    if (offered_folder_problem(spec)) return std::nullopt; // (checked again as it is read: made by anyone)
    const size_t slash = spec.find('/');
    std::string base = spec.substr(0, slash);
    for (char& c : base)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return std::make_pair(base, spec.substr(slash + 1));
}

std::vector<CarriedFile> unpack_dictionaries(std::span<const uint8_t> block)
{
    // "sieve-dicts-v1 U D\n" (U the bytes it makes, D LZMA2's dictionary size), then LZMA2 of: a
    // line per file, "name<TAB>size<TAB>sha256", an empty line, then the files' bytes in that
    // order. Every size is checked before anything is decoded, and every file against its SHA-256
    // after.
    auto bad = [](const std::string& why) { return std::runtime_error("the dictionaries this installer program carries are damaged (" + why + ")"); };
    const auto nl = std::find(block.begin(), block.end(), uint8_t('\n'));
    if (nl == block.end()) throw bad("no head");
    const std::string head(block.begin(), nl);
    if (head.rfind("sieve-dicts-v1 ", 0) != 0) throw bad("not sieve-dicts-v1");
    const std::string sizes = head.substr(15);
    const size_t sp = sizes.find(' ');
    const std::string u = sizes.substr(0, sp), d = sp == std::string::npos ? "" : sizes.substr(sp + 1);
    for (const std::string* n : {&u, &d})
        if (n->empty() || n->size() > 10 || n->find_first_not_of("0123456789") != std::string::npos) throw bad("its sizes");
    const uint64_t unpacked = std::stoull(u), dictionary = std::stoull(d);
    if (dictionary < 4096 || dictionary > (uint64_t(64) << 20)) throw bad("its LZMA2 dictionary size");
    constexpr uint64_t kMost = uint64_t(256) << 20; // (the folder is 12 MB; a quarter of a GiB is past any)
    if (unpacked == 0 || unpacked > kMost) throw bad("a size past " + std::to_string(kMost) + " bytes");
    const std::span<const uint8_t> packed(block.begin() + (nl - block.begin()) + 1, block.end());
    if (const std::optional<uint64_t> made = lzma2_made(packed); !made || *made != unpacked) throw bad("its chunks do not make its size");
    std::vector<uint8_t> all(static_cast<size_t>(unpacked));
    SizeT out_len = all.size(), in_len = packed.size();
    ELzmaStatus status;
    const SRes r = Lzma2Decode(all.data(), &out_len, packed.data(), &in_len, lzma2_property(uint32_t(dictionary)), LZMA_FINISH_END, &status, &kLzmaAlloc);
    if (r != SZ_OK || out_len != all.size() || in_len != packed.size()) throw bad("LZMA2");
    std::vector<CarriedFile> out;
    size_t at = 0;
    uint64_t total = 0;
    for (;;)
    {
        const auto e = std::find(all.begin() + std::ptrdiff_t(at), all.end(), uint8_t('\n'));
        if (e == all.end()) throw bad("its listing does not end");
        const std::string line(all.begin() + std::ptrdiff_t(at), e);
        at = size_t(e - all.begin()) + 1;
        if (line.empty()) break;
        const size_t t1 = line.find('\t'), t2 = line.find('\t', t1 == std::string::npos ? t1 : t1 + 1);
        if (t1 == std::string::npos || t2 == std::string::npos) throw bad("a listing line");
        CarriedFile c;
        c.name = line.substr(0, t1);
        const std::string size = line.substr(t1 + 1, t2 - t1 - 1);
        c.sha256 = line.substr(t2 + 1);
        // (a plain name: no folders, nothing hidden or reaching above)
        if (c.name.empty() || c.name.size() > 128 || c.name[0] == '.' ||
            c.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") != std::string::npos)
            throw bad("a name");
        if (size.empty() || size.size() > 10 || size.find_first_not_of("0123456789") != std::string::npos) throw bad("a size");
        if (name_windows_cannot_hold({c.name})) throw bad("a name Windows cannot hold"); // (CON, aux.txt: a device there)
        if (c.sha256.size() != 64) throw bad("a SHA-256");
        // (its size checked against what the block holds before any of it is set aside: review, 6
        // November 2026, a listed size of ten digits was allocated first)
        const uint64_t n = std::stoull(size);
        if (n > unpacked - total || out.size() >= 256) throw bad("more than it holds");
        c.bytes.resize(size_t(n));
        total += n;
        out.push_back(std::move(c));
    }
    if (at + total != all.size()) throw bad("its files do not fill it");
    for (CarriedFile& c : out)
    {
        std::copy(all.begin() + std::ptrdiff_t(at), all.begin() + std::ptrdiff_t(at + c.bytes.size()), c.bytes.begin());
        at += c.bytes.size();
        if (sha256_hex(c.bytes) != c.sha256) throw bad(c.name + "'s SHA-256 differs");
    }
    return out;
}

void write_address_file(const fs::path& file, const BigUint& address, bool hex)
{
    std::ofstream out(file, std::ios::binary);
    if (hex) out << (address.is_zero() ? std::string("0") : address.to_hex()) << "\n";
    else if (!address.is_zero())
    {
        std::string h = address.to_hex();
        if (h.size() % 2) h.insert(h.begin(), '0');
        auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
        std::vector<char> raw(h.size() / 2);
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = char(nib(h[2 * i]) << 4 | nib(h[2 * i + 1]));
        out.write(raw.data(), std::streamsize(raw.size()));
    }
    finish_writing(out, file);
}

// v31: an archive's members left out (made again into it when it was read): what installs is the tree.
static Manifest without_members(Manifest m)
{
    if (!std::any_of(m.entries.begin(), m.entries.end(), [](const ManifestEntry& e) { return e.member; })) return m;
    std::vector<ManifestEntry> entries;
    std::vector<uint8_t> contents;
    size_t at = 0;
    m.files = 0;
    m.bytes = 0;
    for (ManifestEntry& e : m.entries)
    {
        if (e.dir)
        {
            entries.push_back(std::move(e));
            continue;
        }
        const size_t from = at;
        at += size_t(e.size);
        if (e.member) continue;
        if (m.with_contents && !t_listing_only) contents.insert(contents.end(), m.contents.begin() + std::ptrdiff_t(from), m.contents.begin() + std::ptrdiff_t(at));
        ++m.files;
        m.bytes += e.size;
        entries.push_back(std::move(e));
    }
    m.entries = std::move(entries);
    if (m.with_contents && !t_listing_only) m.contents = std::move(contents);
    return m;
}

Manifest manifest_of_installer_raw(std::vector<uint8_t> raw)
{
    std::vector<uint8_t> bytes = file_of_raw(std::move(raw));
    Manifest m = Manifest::parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), &bytes);
    if (!m.with_addresses && !m.with_contents) throw std::runtime_error("that is a manifest without the files in it (v1): nothing to install from");
    return without_members(std::move(m));
}

Manifest manifest_of_installer(const BigUint& address)
{
    auto bytes = file_at(address);
    Manifest m = Manifest::parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), &bytes);
    if (!m.with_addresses && !m.with_contents) throw std::runtime_error("that is a manifest without the files in it (v1): nothing to install from");
    return without_members(std::move(m));
}

Manifest installable_manifest(const fs::path& file, bool hex)
{
    if (!hex)
    {
        if (auto attached = attached_raw(file)) return manifest_of_installer_raw(std::move(*attached));
        std::ifstream in(file, std::ios::binary);
        char head[16] = {};
        in.read(head, sizeof head);
        if (in.gcount() == 16 && std::memcmp(head, "sieve-manifest-v", 16) == 0)
        {
            auto bytes = read_file_bytes(file);
            Manifest m = Manifest::parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), &bytes);
            if (!m.with_addresses && !m.with_contents)
                throw std::runtime_error("that is a manifest without the files in it (v1): nothing to install from");
            return without_members(std::move(m));
        }
    }
    if (!hex) return manifest_of_installer_raw(read_file_bytes(file));
    return manifest_of_installer(read_address_file(file, hex));
}

Manifest listing_of_installer(const fs::path& file)
{
    struct Only
    {
        Only() { t_listing_only = true; }
        ~Only() { t_listing_only = false; }
    } only;
    Manifest m = installable_manifest(file, false);
    m.contents.clear();
    return m;
}

std::string install_times_text(double decode_seconds, double write_seconds)
{
    auto s = [](double v) {
        char b[32];
        std::snprintf(b, sizeof b, "%.3f s", v);
        return std::string(b);
    };
    return "decoded in " + s(decode_seconds) + ", checked and written in " + s(write_seconds);
}

// After the files: each archive given as its contents said so, and (v22) each RAR made again by the
// same rar, checked against its SHA-256 and put in its contents' place; where it cannot be, its
// contents left as they are and a warning saying why.
static void finish_archives(const Manifest& m, const fs::path& dest, bool force, std::vector<InstallNote>* notes,
                            const std::set<std::string>* keep = nullptr)
{
    auto note = [&](const std::string& t, bool warning) {
        if (notes) notes->push_back({t, warning});
    };
    auto p8 = [](const std::string& p) { return fs::path(std::u8string(p.begin(), p.end())); };
    for (const Manifest::UnpackedArchive& u : m.unpacked)
    {
        if (u.program.empty())
        {
            note(u.archive + " (" + u.format + ", " + std::to_string(u.size) + " bytes) was carried as its contents (Archive and Compressed Formats): " + u.folder +
                     " holds them, not the archive itself",
                 false);
            continue;
        }
        // One archive located alone: its contents are the whole install, straight into dest.
        const std::string under = u.folder + "/";
        const bool alone = std::none_of(m.entries.begin(), m.entries.end(), [&](const ManifestEntry& e) { return e.path.rfind(under, 0) == 0; });
        // (Absolute: rar runs in the folder.)
        const fs::path at = fs::absolute(dest);
        const fs::path folder = alone ? at : at / p8(u.folder), archive = at / p8(u.archive);
        const std::string where = alone ? "the folder installed to" : u.folder;
        auto fail = [&](const std::string& why) { note(u.archive + " was not made again as a RAR: " + why + "; its files are in " + where, true); };
        try
        {
            const auto program = rar::find_program();
            if (!program)
            {
                fail("rar was not found (" + rar::looked() + ")");
                continue;
            }
            const std::string version = rar::program_version(*program);
            if (version != u.program_version)
            {
                fail("the rar found is " + (version.empty() ? std::string("one that gives no version") : version) + ", and it was made by " + u.program_version);
                continue;
            }
            std::error_code ec;
            if (keep && keep->count(u.archive))
            {
                note(u.archive + " was already there and is kept as it was (not made again); its files are in " + where, false);
                continue;
            }
            if (fs::exists(archive, ec) && !force)
            {
                fail(u.archive + " is already there");
                continue;
            }
            // Its members held to the files and folders this install wrote (review of 4 November 2026):
            // their modes and times are set before rar reads them, and they are removed once it is
            // made, so a member naming anything else in the folder installed to is refused.
            {
                std::set<std::string> wrote_files, wrote_dirs;
                for (const ManifestEntry& e : m.entries)
                {
                    std::string p = e.path;
                    if (e.dir)
                    {
                        if (!p.empty() && p.back() == '/') p.pop_back();
                        wrote_dirs.insert(p);
                    }
                    else wrote_files.insert(p);
                    for (size_t at = p.find('/'); at != std::string::npos; at = p.find('/', at + 1)) wrote_dirs.insert(p.substr(0, at));
                }
                const std::string* stray = nullptr;
                for (const rar::Member& mb : u.members)
                {
                    std::string p = alone ? mb.path : under + mb.path;
                    if (!p.empty() && p.back() == '/') p.pop_back();
                    if (!(mb.dir ? wrote_dirs.count(p) : wrote_files.count(p)))
                    {
                        stray = &mb.path;
                        break;
                    }
                }
                if (stray)
                {
                    fail("it lists " + *stray + " as a member, which this install did not write");
                    continue;
                }
            }
            // (The modes as written, put back where the RAR is not made again: a mode from the
            // instructions stays only on files that went into a RAR checked against its SHA-256.)
            std::vector<std::pair<fs::path, fs::perms>> modes;
            for (const rar::Member& mb : u.members)
            {
                const fs::path p = folder / p8(mb.path);
                const fs::file_status st = fs::status(p, ec);
                if (!ec) modes.emplace_back(p, st.permissions());
            }
            auto modes_back = [&] {
                for (const auto& [p, perms] : modes) fs::permissions(p, perms, fs::perm_options::replace, ec);
            };
            std::string why;
            if (!rar::set_times(folder, u.members, why))
            {
                modes_back();
                fail(why);
                continue;
            }
            fs::path made = archive;
            made += ".sieve-making.rar";
            std::string said;
            const int status = rar::make(*program, folder, u.members, u.how, u.switches, made, &said);
            std::vector<uint8_t> bytes;
            {
                std::ifstream f(made, std::ios::binary);
                if (f) bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
            }
            if (status != 0 || bytes.size() != u.size || sha256_hex(bytes) != u.sha256)
            {
                fs::remove(made, ec);
                modes_back();
                fail(status != 0 ? version + " failed (exit status " + std::to_string(status) + ")" : version + " did not make it again byte for byte");
                continue;
            }
            fs::remove(archive, ec);
            fs::rename(made, archive);
            // Its contents taken away again: its files, then its folders (the deepest first, each only if empty).
            for (const rar::Member& mb : u.members)
                if (!mb.dir) fs::remove(folder / p8(mb.path), ec);
            std::vector<std::string> dirs;
            for (const rar::Member& mb : u.members)
            {
                const std::string& p = mb.path;
                for (size_t at = p.find('/'); at != std::string::npos; at = p.find('/', at + 1)) dirs.push_back(p.substr(0, at));
                if (mb.dir) dirs.push_back(p);
            }
            std::sort(dirs.begin(), dirs.end(), [](const std::string& x, const std::string& y) { return x.size() > y.size(); });
            for (const std::string& d : dirs) fs::remove(folder / p8(d), ec); // (only an empty folder goes)
            if (!alone) fs::remove(folder, ec);
            note(u.archive + " made again by " + version + ", checked against its SHA-256", false);
        }
        catch (const std::exception& e)
        {
            fail(e.what()); // (its files are written: an install that went this far is not undone for it)
        }
    }
}

// One file of a manifest, placed: its bytes where they lie in the contents (v3), the place moved on
// past them, or read back from its address (v2) into held. Shared by install_tree and
// files_of_manifest, which say "ends before" in their own words (the installer's, the instructions').
static std::span<const uint8_t> place_file(const Manifest& m, const ManifestEntry& e, size_t& at, std::vector<uint8_t>& held,
                                           const char* ends_before)
{
    if (m.with_contents)
    {
        if (m.contents.size() - at < e.size) throw std::runtime_error(ends_before + e.path);
        const std::span<const uint8_t> view(m.contents.data() + at, size_t(e.size));
        at += size_t(e.size);
        return view;
    }
    held = file_at(e.address == "0" ? BigUint() : BigUint::from_hex(e.address));
    return held;
}

// One placed file checked: its size and SHA-256, then the vault's check (nothing it withholds is
// ever written or read out). An item's own SHA-256 is "-": the tree's, checked when the manifest was
// read, covers it. does_not_give is the caller's own wording, as with place_file.
static void check_placed(const Manifest& m, const ManifestEntry& e, std::span<const uint8_t> bytes, const char* does_not_give)
{
    Sha256 hasher;
    hasher.update(bytes);
    const std::string sha = Sha256::hex(hasher.finish());
    if (bytes.size() != e.size || (sha != e.sha256 && !(m.items && e.sha256 == "-")))
        throw std::runtime_error(does_not_give + e.path + " (its size or SHA-256 is wrong)");
    vault::check_known(bytes, sha, e.path);
}

std::vector<std::pair<std::string, std::vector<uint8_t>>> files_of_manifest(const Manifest& m)
{
    std::vector<std::pair<std::string, std::vector<uint8_t>>> out;
    size_t at = 0;
    for (const ManifestEntry& e : m.entries)
    {
        if (e.dir) continue;
        if (e.path.empty() || e.path[0] == '/' || e.path.find('\\') != std::string::npos || e.path.find(':') != std::string::npos ||
            ("/" + e.path + "/").find("/../") != std::string::npos)
            throw std::runtime_error("the instructions name a file outside their folder: " + e.path);
        // (Placed and checked one at a time, so a file's own fault is said before a later file's.)
        std::vector<uint8_t> held;
        const std::span<const uint8_t> bytes = place_file(m, e, at, held, "the instructions end before ");
        check_placed(m, e, bytes, "the instructions do not give ");
        out.emplace_back(e.path, held.empty() ? std::vector<uint8_t>(bytes.begin(), bytes.end()) : std::move(held));
    }
    return out;
}

bool install_tree(const Manifest& m, const fs::path& dest, bool force, const InstallProgress& progress, const std::atomic<bool>* cancel,
                  std::vector<InstallNote>* notes, const std::set<std::string>* keep)
{
    auto kept = [keep](const std::string& p) { return keep && keep->count(p) != 0; };
    auto cancelled = [cancel] { return cancel && cancel->load(); };
    auto path_of = [&](const std::string& p) { return dest / fs::path(std::u8string(p.begin(), p.end())); };
    // Phase 0: every file cut from the contents (v3) or read back from its address (v2) and
    // checked, before anything is written.
    // (Each file's bytes seen where they lie in the contents, not copied out: an install held them
    // twice. Only a file read back from its address (v2) is held on its own.)
    std::vector<std::pair<const ManifestEntry*, std::vector<uint8_t>>> files;
    std::vector<std::span<const uint8_t>> view;
    for (const ManifestEntry& e : m.entries)
        if (!e.dir) files.emplace_back(&e, std::vector<uint8_t>{});
    view.resize(files.size());
    {
        // Two names that are one where case is ignored would be written one over the other.
        std::vector<std::string> names;
        names.reserve(files.size());
        for (const auto& f : files) names.push_back(f.first->path);
        refuse_names_one_ignoring_case(names, dest);
        // (and a name Windows cannot hold would be another file: the folders' and the root's too,
        // review of 9 November 2026)
        std::vector<std::string> every = names;
        for (const ManifestEntry& e : m.entries)
            if (e.dir) every.push_back(e.path);
        if (!m.root.empty()) every.push_back(m.root);
        refuse_names_windows_cannot_hold(every);
    }
    // (Each file's place first, in order: its bytes where they lie in the contents, or read back
    // from its address.)
    size_t at = 0;
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (cancelled()) return false;
        view[i] = place_file(m, *files[i].first, at, files[i].second, "the installer ends before ");
    }
    // Then each file checked, its size and SHA-256 and the vault's check, on up to 4 threads at
    // once (the vault may decode a picture on each); what fails said as the first file's in order,
    // as one at a time says it. (IDEAS 19.120: one after another, about 4 s a GB on one core.)
    std::vector<std::exception_ptr> failed(files.size());
    std::atomic<size_t> next{0}, done{0};
    auto check = [&](bool reports) {
        for (size_t i; (i = next.fetch_add(1)) < files.size();)
        {
            if (cancelled()) return;
            const ManifestEntry& e = *files[i].first;
            try
            {
                check_placed(m, e, view[i], "the installer does not give ");
            }
            catch (...)
            {
                failed[i] = std::current_exception();
            }
            const size_t n = ++done;
            if (reports && progress) progress(0, n, files.size(), e.path);
        }
    };
    {
        const unsigned threads = unsigned(std::min<size_t>(std::min(4u, std::max(1u, pack_threads())), files.size()));
        std::vector<std::thread> pool;
        for (unsigned t = 1; t < threads; ++t)
        {
            try
            {
                pool.emplace_back(check, false);
            }
            catch (const std::system_error&)
            {
                break; // (a thread not to be had: its share left to the others)
            }
        }
        check(true); // (this thread says how it goes)
        for (auto& t : pool) t.join();
    }
    if (cancelled()) return false;
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (failed[i]) std::rethrow_exception(failed[i]);
        const ManifestEntry& e = *files[i].first;
        if (!kept(e.path) && fs::exists(path_of(e.path)) && !force) throw std::runtime_error(e.path + " is already there");
    }
    if (progress && !files.empty()) progress(0, files.size(), files.size(), files.back().first->path);
    // Phase 1: the folders, then the files, remembering what was made so a cancel can undo it.
    std::vector<fs::path> made_dirs, made_files;
    auto undo = [&] {
        for (auto it = made_files.rbegin(); it != made_files.rend(); ++it) fs::remove(*it);
        for (auto it = made_dirs.rbegin(); it != made_dirs.rend(); ++it)
        {
            std::error_code ec;
            fs::remove(*it, ec); // only if empty: a folder that held something before is kept
        }
    };
    auto make_dirs = [&](const fs::path& d) {
        std::vector<fs::path> chain;
        for (fs::path p = d; !p.empty() && !fs::exists(p); p = p.parent_path()) chain.push_back(p);
        for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        {
            fs::create_directory(*it);
            made_dirs.push_back(*it);
        }
    };
    try
    {
        make_dirs(dest);
        for (const ManifestEntry& e : m.entries)
            if (e.dir) make_dirs(path_of(e.path));
        for (size_t i = 0; i < files.size(); ++i)
        {
            if (cancelled())
            {
                undo();
                return false;
            }
            if (kept(files[i].first->path)) // (already there, and to stay as it is)
            {
                if (progress) progress(1, i + 1, files.size(), files[i].first->path);
                continue;
            }
            const fs::path p = path_of(files[i].first->path);
            make_dirs(p.parent_path());
            const bool existed = fs::exists(p);
            std::ofstream out(p, std::ios::binary);
            if (!existed) made_files.push_back(p); // (undone with the rest if this one fails)
            out.write(reinterpret_cast<const char*>(view[i].data()), std::streamsize(view[i].size()));
            out.close(); // (and only then checked: a small file reaches the disk as it closes)
            if (!out) throw std::runtime_error("cannot write " + p.generic_string());
            if (progress) progress(1, i + 1, files.size(), files[i].first->path);
        }
    }
    catch (...)
    {
        undo();
        throw;
    }
    finish_archives(m, dest, force, notes, keep);
    return true;
}

uint64_t memory_available() { return memory_available_now(); }

} // namespace sieve::cli
