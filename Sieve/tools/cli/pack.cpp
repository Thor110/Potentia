// Sieve CLI -- an installer's files packed (pack.hpp).

#include "cli/pack.hpp"
#include "cli/case_names.hpp"
#include "cli/delta.hpp"
#include "cli/text_spans.hpp"
#include "cli/jpeg_glue.hpp"
#include "cli/gif_lzw.hpp"
#include "cli/flac_wav.hpp"
#include "cli/lossless_sound.hpp"
#include "cli/media_decode.hpp"
#include "cli/tiff_codec.hpp"
#include "cli/pcx_rle.hpp"
#include "cli/mp3_glue.hpp"
#include "cli/png_resave.hpp"
#include "cli/timings.hpp"
#include "cli/crc32.hpp"

#include "sieve/filekind.hpp"
#include "sieve/hex.hpp"
#include "sieve/rope_wave.hpp"
#include "sieve/mix.hpp"
#include "sieve/sha256.hpp"
#include "sieve/varint.hpp"
#include "sieve/stop.hpp"
#include "unpack_7z.hpp"
#include "cli/image_io.hpp"
#include "cli/vault.hpp"
#include "cli/dictionaries.hpp" // load_registry: the folder an installer program carries

// bzlib.h includes <windows.h> on Windows: without these first, its min and max macros break
// std::min and std::max throughout this file.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <bzlib.h>
#include <lzma.h>
#include <zlib.h>
#define ZSTD_STATIC_LINKING_ONLY // its frame header's reader (zstd is linked statically, at a pinned version)
#include <zstd.h>
#include <brotli/decode.h>
#include <brotli/encode.h>
#include <lz4frame.h>
#include "cli/preflate_glue.hpp"
#include <archive.h>
#include <archive_entry.h>

#include "Bra.h"
#include "Lzma2Enc.h"
#include "LzmaEnc.h"
#include "7z.h"
#include "7zCrc.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <tuple>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <deque>
#include <exception>
#include <functional>
#include <fstream>
#include <future>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

namespace sieve::cli {

namespace {

namespace fs = std::filesystem;

} // namespace

// ---- threads (IDEAS §19.99): work made of separate trials runs them at once, each scored as one
// thread scores it and the best taken in the same order (ties to the earlier), so the instructions
// are the same at any thread count. SIEVE_PACK_THREADS sets how many (1: one, as before); unless
// given, every core.
// (A thread doing one file of several at once is given its share instead: InnerThreads.)
thread_local unsigned t_inner_threads = 0;

unsigned pack_threads()
{
    if (t_inner_threads) return t_inner_threads;
    static const unsigned n = [] {
        if (const char* e = std::getenv("SIEVE_PACK_THREADS"))
            if (const int v = std::atoi(e); v >= 1) return unsigned(v);
        return std::max(1u, std::thread::hardware_concurrency());
    }();
    return n;
}

// Memory free now, in bytes, or 0 where it cannot be known.
uint64_t memory_free()
{
#if defined(_WIN32)
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    return GlobalMemoryStatusEx(&m) ? uint64_t(m.ullAvailPhys) : 0;
#elif defined(__linux__) && defined(_SC_AVPHYS_PAGES)
    const long pages = sysconf(_SC_AVPHYS_PAGES), size = sysconf(_SC_PAGESIZE);
    return pages > 0 && size > 0 ? uint64_t(pages) * uint64_t(size) : 0;
#else
    return 0;
#endif
}

namespace {

// How many LZMA2 passes of dictionary `dict` may run at once: the threads, and no more than half
// the memory free holds (a pass at preset 9 takes about twelve times its dictionary); where the
// memory free cannot be known, two for a dictionary above 16 MiB.
unsigned passes_at_once(uint32_t dict)
{
    const unsigned t = pack_threads();
    const uint64_t each = uint64_t(dict) * 12 + (uint64_t(16) << 20), free = memory_free();
    if (free == 0) return dict > (16u << 20) ? std::min(t, 2u) : t;
    return unsigned(std::clamp<uint64_t>(free / 2 / each, 1, t));
}

// For the length of a scope, the threads this thread's work may use (pack_threads), where several
// files are worked on at once and each takes its share of the cores; 0 leaves it as it was.
struct InnerThreads
{
    unsigned old = t_inner_threads;
    explicit InnerThreads(unsigned n) { if (n) t_inner_threads = n; }
    ~InnerThreads() { t_inner_threads = old; }
    InnerThreads(const InnerThreads&) = delete;
    InnerThreads& operator=(const InnerThreads&) = delete;
};

// f(i) for every i below n, on up to `threads` threads (this one among them), each taking the next
// index there is; the threads take on this thread's flag to stop, and with `heard` its progress too
// (one at a time, through a lock).
template <class F>
void for_each_index(size_t n, unsigned threads, F&& f, bool heard = false)
{
    threads = unsigned(std::min<size_t>(std::max(1u, threads), n));
    if (threads <= 1)
    {
        for (size_t i = 0; i < n; ++i) f(i);
        return;
    }
    std::atomic<size_t> next{0};
    std::exception_ptr failed;
    std::mutex failed_mx;
    const std::atomic<int>* stop = current_stop();
    ProgressSink sink;
    std::mutex sink_mx;
    if (heard)
        if (ProgressSink outer = current_progress())
            sink = [outer, &sink_mx](const std::string& what, double best, double of) {
                std::lock_guard<std::mutex> lock(sink_mx);
                outer(what, best, of);
            };
    auto work = [&] {
        try
        {
            for (size_t i; (i = next.fetch_add(1)) < n;) f(i);
        }
        catch (...)
        {
            std::lock_guard<std::mutex> lock(failed_mx);
            if (!failed) failed = std::current_exception();
            next = n; // the rest left undone
        }
    };
    // (and Try every way as this thread has it, the run's or a file's own under Optimise Search, so
    // a file's search on another thread is the file's: found in review, 2 November 2026)
    const bool every = rope_search_every_wave();
    std::vector<std::thread> pool;
    for (unsigned k = 1; k < threads; ++k)
        pool.emplace_back([&, stop, every] {
            const StopScope scope(stop, sink);
            const EveryWaveHere every_here(every);
            work();
        });
    std::optional<StopScope> mine; // (this thread too, so its reports and the others' take turns)
    if (sink) mine.emplace(stop, sink);
    work();
    mine.reset();
    for (std::thread& t : pool) t.join();
    if (failed) std::rethrow_exception(failed);
}

// The smallest LZMA2 dictionary size that holds `n` bytes: 2 or 3 times a power of two, at least
// 4 KiB, at most 64 MiB (preset 9's).
uint32_t dictionary_for(uint64_t n)
{
    for (uint32_t p = 0; p < 40; ++p)
    {
        const uint64_t d = uint64_t(2 | (p & 1)) << (p / 2 + 11);
        if (d >= 4096 && (d >= n || d >= (uint64_t(64) << 20))) return uint32_t(d);
    }
    return uint32_t(64) << 20;
}

// Raw LZMA2 (after the x86 filter, with `x86`) at `preset`, with dictionary `dict`; `lclppb` its
// literal and position settings (lc * 100 + lp * 10 + pb; -1: the preset's own, lc 3 lp 0 pb 2), and
// `nice` its match length (0: the preset's own).
std::vector<uint8_t> encode_lzma2(const std::vector<uint8_t>& data, uint32_t dict, bool x86, uint32_t preset, int lclppb = -1,
                                  uint32_t nice = 0, bool abortable = true)
{
    if (data.empty()) return {};
    lzma_options_lzma opt;
    if (lzma_lzma_preset(&opt, preset)) throw std::runtime_error("liblzma: no such preset");
    opt.dict_size = dict;
    if (lclppb >= 0)
    {
        opt.lc = uint32_t(lclppb / 100);
        opt.lp = uint32_t(lclppb / 10 % 10);
        opt.pb = uint32_t(lclppb % 10);
    }
    if (nice) opt.nice_len = nice;
    const lzma_filter plain[] = {{LZMA_FILTER_LZMA2, &opt}, {LZMA_VLI_UNKNOWN, nullptr}};
    const lzma_filter branch[] = {{LZMA_FILTER_X86, nullptr}, {LZMA_FILTER_LZMA2, &opt}, {LZMA_VLI_UNKNOWN, nullptr}};
    // Fed a MiB at a time (the same stream as at once), so that a force stop (sieve/stop.hpp)
    // abandons it within one: then nothing is returned for non-empty data (Abandoned).
    lzma_stream z = LZMA_STREAM_INIT;
    if (lzma_raw_encoder(&z, x86 ? branch : plain) != LZMA_OK) throw std::runtime_error("liblzma: cannot start");
    std::vector<uint8_t> out(data.size() + data.size() / 16 + 4096);
    constexpr size_t kPiece = size_t(1) << 20;
    size_t at = 0;
    z.next_out = out.data();
    z.avail_out = out.size();
    lzma_ret r = LZMA_OK;
    while (r != LZMA_STREAM_END)
    {
        if (abortable && force_requested())
        {
            lzma_end(&z);
            return {};
        }
        const size_t n = std::min(kPiece, data.size() - at);
        z.next_in = data.data() + at;
        z.avail_in = n;
        at += n;
        const lzma_action action = at == data.size() ? LZMA_FINISH : LZMA_RUN;
        do
        {
            if (z.avail_out == 0)
            {
                const size_t done = out.size();
                out.resize(out.size() * 2);
                z.next_out = out.data() + done;
                z.avail_out = out.size() - done;
            }
            r = lzma_code(&z, action);
            if (r != LZMA_OK && r != LZMA_STREAM_END)
            {
                lzma_end(&z);
                throw std::runtime_error("liblzma: could not compress (" + std::to_string(int(r)) + ")");
            }
        } while (z.avail_in > 0 || z.avail_out == 0 || (action == LZMA_FINISH && r != LZMA_STREAM_END));
    }
    out.resize(size_t(z.total_out));
    lzma_end(&z);
    return out;
}

// One first pass kept (2 November 2026, the review of the weighing's order): where a run has one
// file, carried as it is, its LZMA2 estimate is made as the stream's own first pass would be (preset
// 9e, the stream's dictionary) and kept here, and the stream's first pass over the same bytes takes
// it rather than packing them again. On Edward's enwik9 the estimate (preset 6) took 617 s and the
// stream's first pass 658 s, of the same bytes. Keyed by the bytes' SHA-256, the dictionary, the
// filter and the preset; at most one, let go once the stream is packed.
std::atomic<bool> g_keep_first{false};

// Mixing's tables for a file of 32 KiB or more at least B20 (64 MB), where the newest instructions
// are made (v33 on; older versions make what they made, byte for byte). Mix4Params::for_size gives
// a file tables about twice its size (B16 to B22), which on small files leaves mixing a little
// short: on ten files of 39 KB to 235 KB (programs, a source, JPEGs, a screenshot's pixels, a film,
// a text), B20 made every one smaller than their own size's tables, 0.05% to 3.3% (t32.exe 42,737
// bytes to 41,470), for 0.03 to 0.04 s more a file coded and as much decoded; B22 made them 0.2%
// to 4.1% smaller for about 0.15 s more and 268 MB a file to decode (IDEAS 19.112; 6 November 2026).
std::atomic<bool> g_table_floor{false};

Mix4Params mix4_for(uint64_t bytes, uint32_t width = 0, uint32_t channels = 1, uint32_t dictionary = 0, bool by_use = false)
{
    Mix4Params p = Mix4Params::for_size(bytes, width, channels, dictionary, by_use);
    if (g_table_floor.load(std::memory_order_relaxed) && bytes >= (uint64_t(32) << 10) && p.table_bits < 20) p.table_bits = 20;
    return p;
}
std::mutex g_first_mx;
std::string g_first_key;
std::vector<uint8_t> g_first_code;

std::string first_pass_key(const std::vector<uint8_t>& data, uint32_t dict, bool x86, uint32_t preset)
{
    Sha256 h;
    h.update(std::span<const uint8_t>(data.data(), data.size()));
    return Sha256::hex(h.finish()) + "|" + std::to_string(dict) + "|" + (x86 ? "x" : "p") + "|" + std::to_string(preset);
}

// The kept first pass for these bytes and settings, taken (empty where there is none).
std::vector<uint8_t> take_first_pass(const std::vector<uint8_t>& data, uint32_t dict, bool x86, uint32_t preset)
{
    {
        // (the bytes are hashed only where a pass is kept, and outside the lock: the hash of a
        // large stream takes seconds, and other threads keep or take passes meanwhile)
        std::lock_guard<std::mutex> lock(g_first_mx);
        if (g_first_code.empty()) return {};
    }
    const std::string key = first_pass_key(data, dict, x86, preset);
    std::lock_guard<std::mutex> lock(g_first_mx);
    if (g_first_code.empty() || g_first_key != key) return {};
    g_first_key.clear();
    return std::move(g_first_code);
}

void* sdk_alloc(ISzAllocPtr, size_t size) { return size ? std::malloc(size) : nullptr; }
void sdk_free(ISzAllocPtr, void* address) { std::free(address); }
const ISzAlloc kSdkAlloc = {sdk_alloc, sdk_free};

// The same raw LZMA2 by 7-Zip's own encoder (the LZMA SDK's, single-threaded): level 9, the
// longest match (273), its literal and position settings `lclppb`, dictionary `dict`; for the x86
// stream, after the same x86 filter (the SDK's, as liblzma's: start 0). Its stream is LZMA2 as
// liblzma's is, read by the same readers; it parses differently, so it is sometimes the smaller.
std::vector<uint8_t> encode_lzma2_sdk(const std::vector<uint8_t>& data, uint32_t dict, bool x86, int lclppb)
{
    if (data.empty()) return {};
    // (Copied only for the x86 filter, which works in place: else the encoder reads the data as it is)
    std::vector<uint8_t> filtered;
    if (x86)
    {
        filtered = data;
        UInt32 state = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
        z7_BranchConvSt_X86_Enc(filtered.data(), filtered.size(), 0, &state);
    }
    const std::vector<uint8_t>& in = x86 ? filtered : data;
    CLzma2EncHandle h = Lzma2Enc_Create(&kSdkAlloc, &kSdkAlloc);
    if (!h) throw std::runtime_error("LZMA SDK: out of memory");
    CLzma2EncProps p;
    Lzma2EncProps_Init(&p);
    p.lzmaProps.level = 9;
    p.lzmaProps.dictSize = dict;
    p.lzmaProps.lc = lclppb / 100;
    p.lzmaProps.lp = lclppb / 10 % 10;
    p.lzmaProps.pb = lclppb % 10;
    p.lzmaProps.fb = 273;
    p.lzmaProps.algo = 1;
    p.lzmaProps.btMode = 1;
    p.lzmaProps.numHashBytes = 4;
    p.lzmaProps.numThreads = 1;
    p.blockSize = LZMA2_ENC_PROPS_BLOCK_SIZE_SOLID;
    p.numBlockThreads_Max = p.numBlockThreads_Reduced = p.numTotalThreads = 1;
    Lzma2EncProps_Normalize(&p);
    std::vector<uint8_t> out(in.size() + in.size() / 16 + 4096);
    size_t n = out.size();
    SRes r = Lzma2Enc_SetProps(h, &p);
    if (r == SZ_OK)
    {
        Lzma2Enc_SetDataSize(h, in.size());
        // A force stop (sieve/stop.hpp) breaks it off at its next word of progress.
        static const ICompressProgress kForceStop = {[](ICompressProgressPtr, UInt64, UInt64) -> SRes {
            return force_requested() ? SZ_ERROR_PROGRESS : SZ_OK;
        }};
        r = Lzma2Enc_Encode2(h, nullptr, out.data(), &n, nullptr, in.data(), in.size(), &kForceStop);
    }
    Lzma2Enc_Destroy(h);
    if (r == SZ_ERROR_PROGRESS) return {}; // abandoned
    if (r != SZ_OK) throw std::runtime_error("LZMA SDK: could not compress (" + std::to_string(int(r)) + ")");
    out.resize(n);
    return out;
}

// LZMA2's settings chosen for the stream (`tune`): its literal and position settings (lc, lp, pb)
// tried on its first MiB at preset 6, a few that suit different kinds of bytes (text, bytes with no
// alignment, 2- and 4-byte samples), and the best of them used on the whole stream at preset 9
// extreme, with the preset's match length and a shorter one, and by 7-Zip's own encoder too. The
// stream as the preset makes it is one of the candidates, so a stream never comes out larger than
// without this. The reader needs nothing new: LZMA2 writes lc, lp and pb into its own stream, and
// every reader takes them from there (only the dictionary is in the instructions).
// `abortable`: a force stop may abandon its first pass too, and then nothing is returned (the
// caller has a way round it); every later pass may always be abandoned, the best before it kept.
std::vector<uint8_t> pack_stream(const std::vector<uint8_t>& data, uint32_t dict, bool x86, uint32_t preset = 9 | LZMA_PRESET_EXTREME,
                                 bool tune = false, bool abortable = false)
{
    if (!tune || data.empty())
    {
        if (std::vector<uint8_t> kept = take_first_pass(data, dict, x86, preset); !kept.empty()) return kept;
        const timings::Scope t("pack.lzma2.quick");
        return encode_lzma2(data, dict, x86, preset, -1, 0, abortable); // (empty for data: abandoned by a force stop)
    }
    // How it goes, for whoever is watching (sieve/stop.hpp), and asked to stop: the best so far kept.
    const std::string what = std::string(x86 ? "the x86 stream (" : "the lzma2 stream (") + std::to_string(data.size()) + " bytes)";
    std::vector<uint8_t> best;
    auto said = [&](const std::string& next) {
        progress(what + ": best so far " + std::to_string(best.size()) + " bytes; " + next, double(best.size()), double(data.size()));
    };
    // LZMA2's settings tried on the first MiB at preset 6 (half a second on 120 MB of a GIF's
    // indices); then the preset's own pass, the settings chosen at the preset's match length and at
    // 64, and 7-Zip's own encoder (22 October 2026), all at once, as the memory allows. (Until 6
    // November 2026 the preset's pass ran first, alone beside the trial, and the rest after it: on
    // six GIFs' 120 MB of indices, 65 s, then 67 s. The same passes, compared in the same order, so
    // the same bytes.)
    progress(what + ": trying LZMA2's settings on its first MiB");
    constexpr size_t kSample = size_t(1) << 20;
    const std::vector<uint8_t> sample(data.begin(), data.begin() + std::ptrdiff_t(std::min(data.size(), kSample)));
    const uint32_t sample_dict = dictionary_for(sample.size());
    int chosen = 302;
    {
        const timings::Scope ts("pack.lzma2.settings-trial");
        const std::vector<int> tried = {302, 0, 400, 200, 22, 402, 111};
        std::vector<size_t> sizes(tried.size(), 0);
        for_each_index(tried.size(), pack_threads(), [&](size_t k) {
            if (!stop_requested()) sizes[k] = encode_lzma2(sample, sample_dict, x86, 6, tried[k]).size();
        });
        size_t chosen_size = sizes[0];
        for (size_t k = 1; k < tried.size(); ++k)
            if (sizes[k] && sizes[k] < chosen_size) // in order, ties to the earlier: as one thread chose
            {
                chosen = tried[k];
                chosen_size = sizes[k];
            }
    }
    said("packing it at the preset, and at lc" + std::to_string(chosen / 100) + " lp" + std::to_string(chosen / 10 % 10) + " pb" +
         std::to_string(chosen % 10) + " at two match lengths and with 7-Zip's encoder, at once");
    struct Pass
    {
        uint32_t nice;
        bool sdk;
        bool preset; // the preset's own pass: the one every other must beat
    };
    std::vector<Pass> passes;
    best = take_first_pass(data, dict, x86, preset); // (made as the file's estimate: the same bytes, the same pass)
    if (best.empty()) passes.push_back({0, false, true});
    for (const uint32_t nice : {0u, 64u})
        if (!(chosen == 302 && nice == 0)) passes.push_back({nice, false, false}); // (the preset's own, else)
    passes.push_back({0, true, false});
    std::vector<std::vector<uint8_t>> made(passes.size());
    for_each_index(passes.size(), passes_at_once(dict), [&](size_t k) {
        if (passes[k].preset)
        {
            const timings::Scope t("pack.lzma2.first-pass");
            made[k] = encode_lzma2(data, dict, x86, preset, -1, 0, abortable);
            return;
        }
        if (stop_requested()) return;
        if (passes[k].sdk)
        {
            const timings::Scope tk("pack.lzma2.7zip-pass");
            made[k] = encode_lzma2_sdk(data, dict, x86, chosen);
        }
        else
        {
            const timings::Scope tp("pack.lzma2.tuned-pass");
            made[k] = encode_lzma2(data, dict, x86, preset, chosen, passes[k].nice); // (empty: abandoned)
        }
    });
    if (!passes.empty() && passes[0].preset)
    {
        best = std::move(made[0]);
        if (best.empty()) return best; // (the first pass abandoned by a force stop: the caller has a way round)
        passes.erase(passes.begin());
        made.erase(made.begin());
    }
    // (SIEVE_PASS_SIZES=1 in the environment: each pass's size to standard error, for measuring
    // which passes pay: the preset's, the chosen settings at the preset's match length and at 64,
    // 7-Zip's encoder)
    if (const char* e = std::getenv("SIEVE_PASS_SIZES"); e && *e == '1')
    {
        std::string line = what + ": preset " + std::to_string(best.size()) + " (lc" + std::to_string(chosen / 100) + " lp" + std::to_string(chosen / 10 % 10) +
                           " pb" + std::to_string(chosen % 10) + " chosen)";
        for (size_t k = 0; k < passes.size(); ++k)
            line += std::string(passes[k].sdk ? ", 7-Zip's " : passes[k].nice ? ", nice 64 " : ", chosen ") + std::to_string(made[k].size());
        std::fprintf(stderr, "%s\n", line.c_str());
    }
    for (std::vector<uint8_t>& t : made)
        if (!t.empty() && t.size() < best.size()) best = std::move(t);
    said("done");
    return best;
}

// What a stream of `data` packs to, quickly (preset 6): for choosing between two ways.
// (Abandoned by a force stop, it gives 0: whoever asked checks force_requested() before using it.)
std::atomic<uint32_t> g_sample_floor{0};

// (Each estimate kept by the SHA-256 of what it measured, its dictionary floor beside it: copies of a
// file ask for the same ones over and over, in the masks, the groups and the weighings; 100 copies
// of a 1.2 MB JPEG asked for 201. At most 4,096 kept; a force stop's 0 is not.)
std::mutex g_estimates_mx;
std::unordered_map<std::string, uint64_t> g_estimates;

uint64_t estimate(const std::vector<uint8_t>& data)
{
    if (data.empty()) return 0;
    const std::string key = sha256_hex(data) + "|" + std::to_string(g_sample_floor.load(std::memory_order_relaxed));
    {
        std::lock_guard<std::mutex> lock(g_estimates_mx);
        if (auto it = g_estimates.find(key); it != g_estimates.end()) return it->second;
    }
    const uint64_t n = pack_stream(data, dictionary_for(data.size()), false, 6, false, true).size();
    if (n && !force_requested())
    {
        std::lock_guard<std::mutex> lock(g_estimates_mx);
        if (g_estimates.size() >= 4096) g_estimates.clear();
        g_estimates.emplace(key, n);
    }
    return n;
}

// v13: a file cut into pieces, each coded by the way that suits it: LZMA2 (z, carried in the lzma2
// stream) where its bytes repeat, the rope (r, all of them joined and coded as one) where they do
// not repeat but are unevenly spread. A phone's photo: its metadata to LZMA2, its picture to the
// rope. The pieces in order, each its kind and length; empty where one way would take it all.
struct Pieces
{
    std::vector<std::pair<char, uint64_t>> list;
    std::vector<uint8_t> z, r;
    std::string why; // where it was not cut, why (said in the file's line of the log)
};

Pieces pieces_of_uncached(const std::vector<uint8_t>& b);

// The cuts made in this run, by the file's SHA-256: the File Locator packs a file and weighs it, and
// both cut it into pieces; on a 52 MB film each cut took 170 s (IDEAS §19.97). Only where the cuts
// fall is kept (a few numbers a run), and the two halves made again from the file's bytes when it is
// asked for again: keeping the halves held a second copy of every file cut, up to 1 GiB (the memory
// pass of 7 November 2026). At most 64 kept; a cut a stop ended is not kept.
struct PiecesKept
{
    std::vector<std::pair<char, uint64_t>> list;
    std::string why;
};
std::mutex g_pieces_mx;
std::vector<std::pair<std::string, PiecesKept>> g_pieces;

// The halves of `b` as `list` cuts it: the LZMA2 side's runs one after another, and the rope's.
void pieces_halves(const std::vector<uint8_t>& b, Pieces& p)
{
    uint64_t pos = 0;
    for (const auto& [k, len] : p.list)
    {
        std::vector<uint8_t>& to = k == 'z' ? p.z : p.r;
        to.insert(to.end(), b.begin() + std::ptrdiff_t(pos), b.begin() + std::ptrdiff_t(pos + len));
        pos += len;
    }
}

Pieces pieces_of(const std::vector<uint8_t>& b)
{
    Sha256 h;
    h.update(std::span<const uint8_t>(b.data(), b.size()));
    const std::string key = Sha256::hex(h.finish());
    {
        std::lock_guard<std::mutex> lock(g_pieces_mx);
        for (const auto& [k, kept] : g_pieces)
            if (k == key)
            {
                Pieces p;
                p.list = kept.list;
                p.why = kept.why;
                pieces_halves(b, p);
                return p;
            }
    }
    Pieces p = pieces_of_uncached(b);
    if (stop_requested()) return p;
    std::lock_guard<std::mutex> lock(g_pieces_mx);
    if (g_pieces.size() >= 64) g_pieces.erase(g_pieces.begin());
    g_pieces.emplace_back(key, PiecesKept{p.list, p.why});
    return p;
}

Pieces pieces_of_uncached(const std::vector<uint8_t>& b)
{
    constexpr size_t B = 4096;
    Pieces out;
    if (b.size() < 4 * B)
    {
        out.why = "under 16 KiB";
        return out;
    }
    // Each byte's cost under the whole file's counts (what the rope pays at least, near enough), and
    // each block's under LZMA2 alone: a block is the rope's unless LZMA2 codes it smaller.
    std::vector<uint64_t> count(256, 0);
    for (const uint8_t v : b) ++count[v];
    std::vector<double> bits(256, 0);
    for (int v = 0; v < 256; ++v)
        if (count[size_t(v)]) bits[size_t(v)] = std::log2(double(b.size()) / double(count[size_t(v)]));
    auto rope_cost = [&](size_t from, size_t to) {
        double c = 0;
        for (size_t i = from; i < to; ++i) c += bits[b[i]];
        return c / 8;
    };
    auto lzma_cost = [&](size_t from, size_t to) {
        const std::vector<uint8_t> part(b.begin() + std::ptrdiff_t(from), b.begin() + std::ptrdiff_t(to));
        return double(pack_stream(part, dictionary_for(part.size()), false, 6, false, true).size());
    };
    const size_t blocks = (b.size() + B - 1) / B;
    std::vector<char> kind(blocks);
    std::vector<double> gain(blocks); // what LZMA2 saves over the rope on the block (negative: it costs)
    progress("cutting it into pieces: weighing its " + std::to_string(blocks) + " blocks");
    std::optional<timings::Scope> t_blocks(std::in_place, "pack.pieces.blocks");
    for_each_index(blocks, pack_threads(), [&](size_t k) { // each block on its own: the same at any thread count
        if (stop_requested()) return;
        const size_t from = k * B, to = std::min(b.size(), from + B);
        gain[k] = rope_cost(from, to) - lzma_cost(from, to);
        kind[k] = gain[k] > 0 ? 'z' : 'r';
    });
    t_blocks.reset();
    if (stop_requested()) // asked to stop: not cut (the file whole is still a way)
    {
        out.why = "stopped";
        return out;
    }
    // Runs: one that saves less than 64 bytes over the other way goes to its neighbours' way.
    for (int pass = 0; pass < 2; ++pass)
        for (size_t a = 0; a < blocks;)
        {
            size_t e = a;
            double g = 0;
            while (e < blocks && kind[e] == kind[a]) g += kind[a] == 'z' ? gain[e] : -gain[e], ++e;
            const bool inner = a > 0 && e < blocks;
            if (g < 64 && (inner || pass == 1) && !(a == 0 && e == blocks))
                for (size_t k = a; k < e; ++k) kind[k] = kind[a] == 'z' ? 'r' : 'z';
            a = e;
        }
    std::vector<std::pair<char, uint64_t>> runs;
    for (size_t k = 0; k < blocks; ++k)
    {
        const uint64_t len = std::min(b.size(), (k + 1) * B) - k * B;
        if (!runs.empty() && runs.back().first == kind[k]) runs.back().second += len;
        else runs.emplace_back(kind[k], len);
    }
    if (runs.size() < 2)
    {
        out.why = "all " + std::to_string(blocks) + " blocks of 4 KiB went to " + (runs.empty() || runs[0].first == 'z' ? "LZMA2" : "the rope") +
                  ": nothing to cut";
        return out;
    }
    // Each boundary moved, up to a block either way, to where the two ways cost least: the LZMA2
    // side packed again at each step (where its run is no longer than 1 MiB), over a window of at
    // most 16 KiB beyond the steps, fixed while the boundary moves (so every step is weighed over
    // the same bytes but its own; the whole run, packed at every step, made a file of many runs take
    // hours: IDEAS §19.97), the rope's side counted over the two blocks around the boundary. The
    // steps are 512 bytes first, then 64 within 448 of the best of those (IDEAS §19.99: on every
    // file measured, the same places as every 64 bytes over 64 KiB, in a twelfth of the time).
    const timings::Scope t_bounds("pack.pieces.boundaries");
    constexpr uint64_t kWindow = uint64_t(16) << 10;
    uint64_t start = 0;
    for (size_t j = 0; j + 1 < runs.size(); ++j)
    {
        const uint64_t edge = start + runs[j].second, end = edge + runs[j + 1].second;
        const bool z_left = runs[j].first == 'z';
        const uint64_t zlen = z_left ? runs[j].second : runs[j + 1].second;
        if (j % 16 == 0) progress("cutting it into pieces: moving boundary " + std::to_string(j + 1) + " of " + std::to_string(runs.size() - 1));
        if (stop_requested()) // asked to stop: this boundary and the rest stay where the blocks put them
        {
            start += runs[j].second;
            continue;
        }
        const uint64_t lo0 = std::max(start + 64, edge >= B ? edge - B : 0), hi0 = std::min(end - 64, edge + B);
        if (zlen <= (uint64_t(1) << 20) && lo0 <= edge && edge <= hi0)
        {
            const uint64_t lo = std::max(start + 64, edge >= B ? edge - B : 0), hi = std::min(end - 64, edge + B);
            const uint64_t wlo = edge >= B ? edge - B : 0, whi = std::min(uint64_t(b.size()), edge + B);
            const uint64_t zfrom = std::max(start, lo >= kWindow ? lo - kWindow : 0), zto = std::min(end, hi + kWindow);
            // Every step weighed at once, then the cheapest taken in order (ties to the earlier).
            auto weigh = [&](uint64_t first, uint64_t last, uint64_t step, uint64_t& best_e) {
                const size_t steps = size_t((last - first) / step + 1);
                std::vector<double> cost(steps);
                for_each_index(steps, pack_threads(), [&](size_t k) {
                    const uint64_t e = first + step * uint64_t(k);
                    cost[k] = z_left ? lzma_cost(size_t(zfrom), size_t(e)) + rope_cost(size_t(e), size_t(whi))
                                     : lzma_cost(size_t(e), size_t(zto)) + rope_cost(size_t(wlo), size_t(e));
                });
                double best = -1;
                for (size_t k = 0; k < steps; ++k)
                    if (best < 0 || cost[k] < best)
                    {
                        best = cost[k];
                        best_e = first + step * uint64_t(k);
                    }
            };
            const uint64_t first = lo + (edge - lo) % 64;
            const uint64_t last = first + (hi - first) / 64 * 64;
            uint64_t best_e = edge;
            weigh(first, last, 512, best_e);
            weigh(std::max(first, best_e >= 448 ? best_e - 448 : 0), std::min(last, best_e + 448), 64, best_e);
            runs[j].second = best_e - start;
            runs[j + 1].second = end - best_e;
        }
        start += runs[j].second;
    }
    out.list = std::move(runs);
    pieces_halves(b, out);
    return out;
}

std::string pieces_text(const std::vector<std::pair<char, uint64_t>>& list)
{
    std::string t;
    for (const auto& [k, len] : list) t += std::string(t.empty() ? "" : " ") + k + std::to_string(len);
    return t;
}

// ---- v14: archives ("Archive and Compressed Formats")

bool is_xz(const std::vector<uint8_t>& b)
{
    static const uint8_t sig[6] = {0xFD, '7', 'z', 'X', 'Z', 0x00};
    return b.size() >= 32 && std::equal(sig, sig + 6, b.begin());
}

// What an xz file holds, or nothing if liblzma cannot read it (or it is not one stream).
// Whether what an archive holds, read so far (n bytes), has outgrown the memory: more than is still
// free beside it, about half what was free. A file of a few kilobytes can hold gigabytes of zeros (a
// decompression bomb); read past this it is refused as not an archive this reads (the File Locator
// then carries it as it is, and Extract says so). Where the memory free cannot be known, no limit.
static bool past_inner_limit(size_t n)
{
    // Asked from 16 MiB, and then at each 16 MiB more of one read (memory_free asks the system, so
    // not at every piece): a folder of many archives each under the old 256 MiB went unchecked
    // (6 November 2026), and what earlier ones made is already out of what is free.
    constexpr size_t kStep = size_t(16) << 20;
    thread_local size_t asked_at = 0;
    if (n < kStep)
    {
        asked_at = 0; // (a new read)
        return false;
    }
    if (n < asked_at) asked_at = 0;
    if (asked_at && n - asked_at < kStep) return false;
    asked_at = n;
    const uint64_t free_now = memory_free();
    return free_now && n > free_now;
}

std::optional<std::vector<uint8_t>> xz_inner(const std::vector<uint8_t>& b)
{
    lzma_stream z = LZMA_STREAM_INIT;
    // (Concatenated: streams one after another, as `cat a.xz b.xz` makes, are read as one; such a
    // file is never remade, the recipe being for one stream, and is carried as what it holds.)
    if (lzma_stream_decoder(&z, UINT64_MAX, LZMA_CONCATENATED) != LZMA_OK) return std::nullopt;
    std::vector<uint8_t> out;
    std::vector<uint8_t> buf(1 << 20);
    z.next_in = b.data();
    z.avail_in = b.size();
    lzma_ret r = LZMA_OK;
    while (r == LZMA_OK)
    {
        z.next_out = buf.data();
        z.avail_out = buf.size();
        r = lzma_code(&z, LZMA_FINISH);
        out.insert(out.end(), buf.data(), buf.data() + (buf.size() - z.avail_out));
        if (past_inner_limit(out.size())) r = LZMA_MEMLIMIT_ERROR;
    }
    const bool whole = r == LZMA_STREAM_END && z.avail_in == 0;
    lzma_end(&z);
    if (!whole) return std::nullopt;
    return out;
}

// ---- gzip and zip (v17's gzip remade exactly; both carried as their contents)

bool is_gzip(const std::vector<uint8_t>& b) { return b.size() >= 18 && b[0] == 0x1F && b[1] == 0x8B && b[2] == 8; }

// One gzip member at `start`: its header's length (to the deflate), or 0 if it is not one this reads.
size_t gzip_header_size(const std::vector<uint8_t>& b, size_t start = 0)
{
    if (b.size() < start + 18 || b[start] != 0x1F || b[start + 1] != 0x8B || b[start + 2] != 8) return 0;
    const uint8_t flg = b[start + 3];
    if (flg & 0xE0) return 0;
    size_t at = start + 10;
    if (flg & 4)
    {
        if (at + 2 > b.size()) return 0;
        at += 2 + size_t(b[at] | b[at + 1] << 8);
    }
    for (const uint8_t bit : {uint8_t(8), uint8_t(16)})
        if (flg & bit)
        {
            while (at < b.size() && b[at]) ++at;
            ++at;
        }
    if (flg & 2) at += 2;
    return at < b.size() ? at - start : 0;
}

// Raw deflate undone (zlib), all of it, with how much input it took; nothing if it is not whole.
std::optional<std::vector<uint8_t>> inflate_raw(const uint8_t* in, size_t n, size_t* used, uint64_t expect = UINT64_MAX)
{
    z_stream z{};
    if (inflateInit2(&z, -15) != Z_OK) return std::nullopt;
    std::vector<uint8_t> out;
    std::vector<uint8_t> buf(1 << 20);
    // (Its input given a gigabyte at a time: zlib's counts are 32 bits, and a member past 4 GiB was
    // read as its first 4 GiB.)
    size_t fed = 0;
    int r = Z_OK;
    while (r == Z_OK || (r == Z_BUF_ERROR && z.avail_in == 0 && fed < n)) // (out of input: the next gigabyte)
    {
        if (z.avail_in == 0 && fed < n)
        {
            const size_t k = std::min<size_t>(n - fed, size_t(1) << 30);
            z.next_in = const_cast<Bytef*>(in + fed);
            z.avail_in = uInt(k);
            fed += k;
        }
        z.next_out = buf.data();
        z.avail_out = uInt(buf.size());
        r = inflate(&z, Z_NO_FLUSH);
        out.insert(out.end(), buf.data(), buf.data() + (buf.size() - z.avail_out));
        if (out.size() > expect || past_inner_limit(out.size())) break;
        if (r == Z_BUF_ERROR && z.avail_in == 0 && fed >= n) break;
    }
    const bool whole = r == Z_STREAM_END;
    if (used) *used = fed - z.avail_in;
    inflateEnd(&z);
    if (!whole) return std::nullopt;
    return out;
}

// What a gzip file holds: every member of it (pigz -i and `cat a.gz b.gz` make several), each one's
// CRC and length checked, nothing after the last; and how many members.
std::optional<std::vector<uint8_t>> gzip_inner(const std::vector<uint8_t>& b, size_t* members = nullptr)
{
    std::vector<uint8_t> all;
    size_t at = 0, n = 0;
    while (at < b.size())
    {
        const size_t h = gzip_header_size(b, at);
        if (!h || b.size() < at + h + 8) return std::nullopt;
        size_t used = 0;
        auto out = inflate_raw(b.data() + at + h, b.size() - at - h, &used);
        if (!out || at + h + used + 8 > b.size()) return std::nullopt;
        const uint8_t* t = b.data() + at + h + used;
        const uint32_t crc = uint32_t(t[0]) | uint32_t(t[1]) << 8 | uint32_t(t[2]) << 16 | uint32_t(t[3]) << 24;
        const uint32_t len = uint32_t(t[4]) | uint32_t(t[5]) << 8 | uint32_t(t[6]) << 16 | uint32_t(t[7]) << 24;
        if (crc32_of(out->data(), out->size()) != crc || uint32_t(out->size()) != len) return std::nullopt;
        if (all.empty()) all = std::move(*out);
        else
        {
            // (Appended by resize and copy: the same bytes as insert, which GCC 13 wrongly warns of
            // here once this is inlined.)
            const size_t was = all.size();
            all.resize(was + out->size());
            std::copy(out->begin(), out->end(), all.begin() + std::ptrdiff_t(was));
        }
        at += h + used + 8;
        ++n;
    }
    if (members) *members = n;
    return all;
}

std::vector<uint8_t> deflate_raw(const std::vector<uint8_t>& in, int level, int mem)
{
    z_stream z{};
    if (deflateInit2(&z, level, Z_DEFLATED, -15, mem, Z_DEFAULT_STRATEGY) != Z_OK) throw std::runtime_error("zlib could not start");
    std::vector<uint8_t> out(deflateBound(&z, uLong(in.size())) + 16);
    z.next_in = const_cast<Bytef*>(in.data());
    z.avail_in = uInt(in.size());
    z.next_out = out.data();
    z.avail_out = uInt(out.size());
    const int r = deflate(&z, Z_FINISH);
    const size_t n = out.size() - z.avail_out;
    deflateEnd(&z);
    if (r != Z_STREAM_END) throw std::runtime_error("zlib could not pack");
    out.resize(n);
    return out;
}

// Whether deflate_raw(in, level, mem) would give `want`, found without making all of it: the input
// is given whole, as deflate_raw gives it, and the output taken 64 KiB at a time and compared as it
// comes, stopping at the first byte that differs. At levels 1 to 9 zlib's output does not depend on
// how much room it is given for it (level 0's stored blocks do, so it is not taken here). (Review 5:
// a gzip that zlib did not make cost 18 whole deflates before any was compared.)
bool deflate_raw_gives(const std::vector<uint8_t>& in, int level, int mem, std::span<const uint8_t> want)
{
    if (level < 1 || level > 9) return deflate_raw(in, level, mem) == std::vector<uint8_t>(want.begin(), want.end());
    z_stream z{};
    if (deflateInit2(&z, level, Z_DEFLATED, -15, mem, Z_DEFAULT_STRATEGY) != Z_OK) throw std::runtime_error("zlib could not start");
    std::vector<uint8_t> out(size_t(64) << 10);
    z.next_in = const_cast<Bytef*>(in.data());
    z.avail_in = uInt(in.size());
    size_t got = 0;
    bool same = true;
    for (;;)
    {
        z.next_out = out.data();
        z.avail_out = uInt(out.size());
        const int r = deflate(&z, Z_FINISH);
        if (r != Z_OK && r != Z_STREAM_END)
        {
            deflateEnd(&z);
            throw std::runtime_error("zlib could not pack");
        }
        const size_t n = out.size() - z.avail_out;
        if (n > want.size() - got || !std::equal(out.begin(), out.begin() + std::ptrdiff_t(n), want.begin() + std::ptrdiff_t(got)))
        {
            same = false;
            break;
        }
        got += n;
        if (r == Z_STREAM_END)
        {
            same = got == want.size();
            break;
        }
    }
    deflateEnd(&z);
    return same;
}

// A zip's entries, read into memory: stored and deflated ones, each checked against its CRC; the
// one top folder left out as a 7z's is. Nothing where any entry is encrypted, in another method,
// zip64, or named so it could leave its folder.
std::optional<std::vector<sieve::install::InMemory>> zip_entries(const std::vector<uint8_t>& b, bool leave_out_top = true)
{
    auto u16 = [&](size_t at) { return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8; };
    auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
    if (b.size() < 22 || u32(0) != 0x04034b50) return std::nullopt;
    size_t eocd = std::string::npos;
    for (size_t at = b.size() - 22 + 1; at-- > 0 && b.size() - at <= 65557;)
        if (u32(at) == 0x06054b50)
        {
            eocd = at;
            break;
        }
    if (eocd == std::string::npos) return std::nullopt;
    const uint32_t count = u16(eocd + 10), cd_size = u32(eocd + 12), cd_at = u32(eocd + 16);
    if (count == 0xFFFF || cd_at == 0xFFFFFFFFu || size_t(cd_at) + cd_size > eocd) return std::nullopt;
    std::vector<sieve::install::InMemory> out;
    size_t at = cd_at;
    uint64_t held = 0; // (what its entries say they hold, as they are read: past the memory, refused)
    for (uint32_t k = 0; k < count; ++k)
    {
        if (at + 46 > b.size() || u32(at) != 0x02014b50) return std::nullopt;
        held += u32(at + 24);
        if (past_inner_limit(size_t(std::min<uint64_t>(held, SIZE_MAX)))) return std::nullopt;
        const uint32_t flags = u16(at + 8), method = u16(at + 10), crc = u32(at + 16), csize = u32(at + 20), usize = u32(at + 24);
        const uint32_t nlen = u16(at + 28), xlen = u16(at + 30), clen = u16(at + 32), local = u32(at + 42);
        if (at + 46 + nlen > b.size()) return std::nullopt;
        std::string name(b.begin() + std::ptrdiff_t(at + 46), b.begin() + std::ptrdiff_t(at + 46 + nlen));
        at += 46 + nlen + xlen + clen;
        if ((flags & 1) || (method != 0 && method != 8) || csize == 0xFFFFFFFFu || usize == 0xFFFFFFFFu) return std::nullopt;
        // Its name: relative, '/' between parts, no "." or ".." part, no drive, no backslash.
        if (name.empty() || name[0] == '/' || name.find('\\') != std::string::npos || name.find(':') != std::string::npos) return std::nullopt;
        for (size_t p = 0; p <= name.size();)
        {
            size_t slash = name.find('/', p);
            if (slash == std::string::npos) slash = name.size();
            const std::string part = name.substr(p, slash - p);
            if (part == "." || part == ".." || (part.empty() && slash != name.size() && slash + 1 != name.size())) return std::nullopt;
            p = slash + 1;
        }
        sieve::install::InMemory m;
        m.entry.dir = name.back() == '/';
        m.entry.path = m.entry.dir ? name.substr(0, name.size() - 1) : name;
        if (!m.entry.dir)
        {
            if (size_t(local) + 30 > b.size() || u32(local) != 0x04034b50) return std::nullopt;
            const size_t data = size_t(local) + 30 + u16(local + 26) + u16(local + 28);
            if (data + csize > b.size()) return std::nullopt;
            if (method == 0)
            {
                if (csize != usize) return std::nullopt;
                m.bytes.assign(b.begin() + std::ptrdiff_t(data), b.begin() + std::ptrdiff_t(data + csize));
            }
            else
            {
                size_t used = 0;
                auto got = inflate_raw(b.data() + data, csize, &used, usize);
                if (!got || got->size() != usize) return std::nullopt;
                m.bytes = std::move(*got);
            }
            if (crc32_of(m.bytes.data(), m.bytes.size()) != crc) return std::nullopt;
            m.entry.size = m.bytes.size();
        }
        out.push_back(std::move(m));
    }
    // One top folder: every entry is it or inside it, at least one inside: left out.
    if (!out.empty() && leave_out_top)
    {
        const std::string top = out[0].entry.path.substr(0, out[0].entry.path.find('/'));
        bool one = true, inside = false;
        for (const auto& m : out)
        {
            const std::string& p = m.entry.path;
            if (p.substr(0, p.find('/')) != top || (p == top && !m.entry.dir)) one = false;
            if (p.size() > top.size()) inside = true;
        }
        if (one && inside)
        {
            std::vector<sieve::install::InMemory> kept;
            for (auto& m : out)
                if (m.entry.path != top)
                {
                    m.entry.path = m.entry.path.substr(top.size() + 1);
                    kept.push_back(std::move(m));
                }
            out = std::move(kept);
        }
    }
    return out;
}

// ---- The archives libarchive reads (v20): RAR (4 and 5), cab, ISO 9660, LHA, cpio, ar and WARC,
// read whole into memory, as zip's are, and carried as their contents (never remade: Sieve has none
// of their encoders). Nothing where an entry is a link, a device, encrypted, named twice, or named so
// it could leave its folder; or where libarchive cannot read every entry. Its format's name, the "u"
// line's, in `format`.
// Whether a name is well-formed UTF-8 (no overlong forms, surrogates or values past U+10FFFF).
bool valid_utf8(std::string_view s)
{
    for (size_t i = 0; i < s.size();)
    {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!n || i + n > s.size()) return false;
        uint32_t v = n == 1 ? c : n == 2 ? c & 31 : n == 3 ? c & 15 : c & 7;
        for (size_t k = 1; k < n; ++k)
        {
            const unsigned char d = static_cast<unsigned char>(s[i + k]);
            if ((d >> 6) != 2) return false;
            v = v << 6 | (d & 63);
        }
        if ((n == 2 && v < 0x80) || (n == 3 && v < 0x800) || (n == 4 && v < 0x10000) || v > 0x10FFFF || (v >= 0xD800 && v < 0xE000)) return false;
        i += n;
    }
    return true;
}

std::optional<std::vector<sieve::install::InMemory>> libarchive_entries(const std::vector<uint8_t>& b, std::string& format, size_t* links_left_out = nullptr)
{
    // Extracting (links_left_out given: read_any_archive): tar and zip too, a link left out rather
    // than the archive refused, and the top folder kept, as an archiver's Extract does.
    const bool extract = links_left_out != nullptr;
    struct archive* a = archive_read_new();
    if (!a) return std::nullopt;
    archive_read_support_format_rar(a);
    archive_read_support_format_rar5(a);
    archive_read_support_format_cab(a);
    archive_read_support_format_iso9660(a);
    archive_read_support_format_lha(a);
    archive_read_support_format_cpio(a);
    archive_read_support_format_ar(a);
    archive_read_support_format_warc(a);
    // (A tar too, under Archive and compressed formats' permanent: installed as its files.)
    archive_read_support_format_tar(a);
    if (extract) archive_read_support_format_zip(a);
    std::vector<sieve::install::InMemory> out;
    std::unordered_set<std::string> names;
    size_t held = 0; // (every member read so far)
    bool ok = archive_read_open_memory(a, b.data(), b.size()) == ARCHIVE_OK;
    struct archive_entry* en = nullptr;
    while (ok)
    {
        const int r = archive_read_next_header(a, &en);
        if (r == ARCHIVE_EOF) break;
        // (A warning, extracting, is a name it could not convert: taken as held, below.)
        if (r != ARCHIVE_OK && !(extract && r == ARCHIVE_WARN)) { ok = false; break; }
        // (A name libarchive cannot give as UTF-8, one in a code page, is refused: the listing's names are UTF-8.)
        const char* raw = archive_entry_pathname_utf8(en);
        std::string name = raw ? raw : "";
        // Extracting: where libarchive cannot convert a name (a tar's, in the "C" locale this runs
        // in), the name as the archive holds it, where that is UTF-8 already, as a tar's nearly
        // always is.
        if (!raw && extract)
            if (const char* as_held = archive_entry_pathname(en); as_held && valid_utf8(as_held)) name = as_held;
        while (name.size() > 2 && name.compare(0, 2, "./") == 0) name.erase(0, 2);
        const auto type = archive_entry_filetype(en); // (auto: libarchive's own mode type, mode_t having none on Windows)
        const bool dir = type == AE_IFDIR;
        if (dir && (name == "." || name == "./")) continue; // the root's own entry (an ISO's)
        if (dir && !name.empty() && name.back() == '/') name.pop_back();
        if (extract && (type == AE_IFLNK || archive_entry_hardlink(en)))
        {
            ++*links_left_out;
            continue;
        }
        if ((type != AE_IFREG && !dir) || archive_entry_hardlink(en) || archive_entry_is_encrypted(en) || name.empty() || name[0] == '/' ||
            name.find('\\') != std::string::npos || name.find(':') != std::string::npos)
        {
            ok = false;
            break;
        }
        for (size_t p = 0; ok && p <= name.size();)
        {
            size_t slash = name.find('/', p);
            if (slash == std::string::npos) slash = name.size();
            const std::string part = name.substr(p, slash - p);
            if (part.empty() || part == "." || part == "..") ok = false;
            p = slash + 1;
        }
        if (!ok || !names.insert(name).second) { ok = false; break; }
        sieve::install::InMemory m;
        m.entry.dir = dir;
        m.entry.path = name;
        if (!dir)
        {
            std::vector<uint8_t> buf(size_t(1) << 20);
            for (;;)
            {
                const la_ssize_t n = archive_read_data(a, buf.data(), buf.size());
                if (n < 0) { ok = false; break; }
                if (n == 0) break;
                m.bytes.insert(m.bytes.end(), buf.data(), buf.data() + n);
                // (every member read so far, against the memory: a RAR, cab or ISO can declare and
                // make gigabytes from kilobytes, as any compressed file can; 6 November 2026)
                held += size_t(n);
                if (past_inner_limit(held))
                {
                    ok = false;
                    break;
                }
            }
            if (ok && archive_entry_size_is_set(en) && uint64_t(archive_entry_size(en)) != m.bytes.size()) ok = false;
        }
        if (ok) out.push_back(std::move(m));
    }
    const int fmt = archive_format(a) & ARCHIVE_FORMAT_BASE_MASK;
    archive_read_free(a);
    if (!ok || out.empty()) return std::nullopt;
    format = fmt == ARCHIVE_FORMAT_RAR || fmt == ARCHIVE_FORMAT_RAR_V5 ? "rar" : fmt == ARCHIVE_FORMAT_CAB ? "cab" : fmt == ARCHIVE_FORMAT_ISO9660 ? "iso" :
             fmt == ARCHIVE_FORMAT_LHA ? "lha" : fmt == ARCHIVE_FORMAT_CPIO ? "cpio" : fmt == ARCHIVE_FORMAT_AR ? "ar" : fmt == ARCHIVE_FORMAT_WARC ? "warc" :
             fmt == ARCHIVE_FORMAT_TAR ? "tar" : extract && fmt == ARCHIVE_FORMAT_ZIP ? "zip" : "";
    if (format.empty()) return std::nullopt;
    if (extract) return out;
    // One top folder: every entry is it or inside it, at least one inside: left out (as a zip's).
    const std::string top = out[0].entry.path.substr(0, out[0].entry.path.find('/'));
    bool one = true, inside = false;
    for (const auto& m : out)
    {
        const std::string& p = m.entry.path;
        if (p.substr(0, p.find('/')) != top || (p == top && !m.entry.dir)) one = false;
        if (p.size() > top.size()) inside = true;
    }
    if (one && inside)
    {
        std::vector<sieve::install::InMemory> kept;
        for (auto& m : out)
            if (m.entry.path != top)
            {
                m.entry.path = m.entry.path.substr(top.size() + 1);
                kept.push_back(std::move(m));
            }
        out = std::move(kept);
    }
    return out;
}

// ---- Deflate made again exactly, whoever made it (v21, 25 October 2026): preflate (pinned in
// CMakeLists.txt) splits a deflate stream into what it holds and its difference from preflate's own
// deflate, a few bytes where zlib made it, about a tenth of the stream where 7-Zip did; and makes the
// stream again from the two. A file holding deflate streams (a gzip, a zip) is carried as a skeleton
// and the data it holds: the skeleton a varint of its segments' count, then each segment, a byte and
// its numbers: 0 bytes as they are (a varint of how many, then them); 1 data stored (a varint of how
// much of the data); 2 a deflate stream (a varint of how much of the data it holds, a varint of its
// difference's length, then the difference). The data is what follows the skeleton, taken in order.

// LZMA2's dictionary from its byte (0 to 40).
uint32_t lzma2_dict(uint8_t b) { return b >= 40 ? 0xFFFFFFFFu : (2u | (b & 1u)) << (b / 2 + 11); }

// The block size 7-Zip's LZMA2 uses when it encodes in blocks (its threads': Lzma2EncProps_Normalize).
uint64_t lzma2_auto_block(uint8_t dict_byte)
{
    const uint64_t dict = lzma2_dict(dict_byte);
    uint64_t bs = dict << 2;
    bs = std::clamp<uint64_t>(bs, uint64_t(1) << 20, uint64_t(1) << 28);
    if (bs < dict) bs = dict;
    bs += (uint64_t(1) << 20) - 1;
    bs &= ~((uint64_t(1) << 20) - 1);
    return bs;
}

// An LZMA2 (dictionary byte `props[0]`) or LZMA (`props` its 5 bytes: lc/lp/pb and dictionary) stream
// by the LZMA SDK at `level`, single-threaded, in blocks of `block` bytes (0: solid), after the x86
// filter where `x86`: as 7-Zip writes a 7z's (LZMA with no end mark, its size known).
std::vector<uint8_t> sdk_stream(std::vector<uint8_t> in, bool lzma2, const uint8_t* props, int level, uint64_t block, bool x86)
{
    if (x86)
    {
        UInt32 state = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
        z7_BranchConvSt_X86_Enc(in.data(), in.size(), 0, &state);
    }
    std::vector<uint8_t> out(in.size() + in.size() / 2 + 65536);
    size_t n = out.size();
    SRes r;
    if (lzma2)
    {
        CLzma2EncHandle h = Lzma2Enc_Create(&kSdkAlloc, &kSdkAlloc);
        if (!h) throw std::runtime_error("LZMA SDK: out of memory");
        CLzma2EncProps p;
        Lzma2EncProps_Init(&p);
        p.lzmaProps.level = level;
        p.lzmaProps.dictSize = lzma2_dict(props[0]);
        p.lzmaProps.numThreads = 1;
        p.blockSize = block ? block : LZMA2_ENC_PROPS_BLOCK_SIZE_SOLID;
        r = Lzma2Enc_SetProps(h, &p);
        if (r == SZ_OK)
        {
            Lzma2Enc_SetDataSize(h, in.size());
            r = Lzma2Enc_Encode2(h, nullptr, out.data(), &n, nullptr, in.data(), in.size(), nullptr);
        }
        Lzma2Enc_Destroy(h);
    }
    else
    {
        CLzmaEncProps p;
        LzmaEncProps_Init(&p);
        p.level = level;
        p.dictSize = uint32_t(props[1]) | uint32_t(props[2]) << 8 | uint32_t(props[3]) << 16 | uint32_t(props[4]) << 24;
        p.lc = props[0] % 9;
        p.lp = props[0] / 9 % 5;
        p.pb = props[0] / 45;
        p.numThreads = 1;
        Byte pr[5];
        SizeT ps = 5, on = n;
        r = props[0] < 225 ? LzmaEncode(out.data(), &on, in.data(), in.size(), &p, pr, &ps, 0, nullptr, &kSdkAlloc, &kSdkAlloc) : SZ_ERROR_PARAM;
        n = on;
    }
    if (r != SZ_OK) throw std::runtime_error("LZMA SDK: could not compress (" + std::to_string(int(r)) + ")");
    out.resize(n);
    return out;
}

uint64_t sk_get_varint(std::span<const uint8_t> in, size_t& at)
{
    uint64_t v = 0;
    if (const sieve::VarintFault f = sieve::read_varint(in, at, v); f != sieve::VarintFault::none)
        throw std::runtime_error(f == sieve::VarintFault::ends ? "a deflate skeleton ends early" : std::string("a deflate skeleton ") + sieve::varint_fault_text(f));
    return v;
}

struct DeflateSkeleton
{
    std::vector<uint8_t> head; // the segments, without their count
    std::vector<uint8_t> data;
    uint64_t segments = 0;
    void literal(const uint8_t* p, size_t n)
    {
        if (!n) return;
        head.push_back(0);
        write_varint(head, n);
        head.insert(head.end(), p, p + n);
        ++segments;
    }
    void stored(const uint8_t* p, size_t n)
    {
        head.push_back(1);
        write_varint(head, n);
        data.insert(data.end(), p, p + n);
        ++segments;
    }
    bool deflated(const uint8_t* p, size_t n)
    {
        const std::vector<uint8_t> raw(p, p + n);
        std::vector<uint8_t> un, diff;
        if (!preflate_split(raw, un, diff)) return false;
        head.push_back(2);
        write_varint(head, un.size());
        write_varint(head, diff.size());
        head.insert(head.end(), diff.begin(), diff.end());
        data.insert(data.end(), un.begin(), un.end());
        ++segments;
        return true;
    }
    // An LZMA2 (kind 3) or LZMA (kind 4) stream, as 7-Zip writes them in a 7z, made again by the LZMA
    // SDK's encoder: `un` what it holds (before any x86 filter), its settings as the 7z names them, the
    // level found by trying (each first on its first MiB, where it is longer); false if none gives it
    // back.
    bool lzma_stream(const uint8_t* p, size_t n, const std::vector<uint8_t>& un, bool lzma2, const uint8_t* props, bool x86)
    {
        for (const int level : {5, 7, 9, 0, 1, 3, 6, 4, 2, 8})
            for (const uint64_t block : {uint64_t(0), uint64_t(1)})
            {
                if (!lzma2 && block) continue;
                const uint64_t bs = block ? lzma2_auto_block(props[0]) : 0;
                if (un.size() > (size_t(2) << 20))
                {
                    const std::vector<uint8_t> part(un.begin(), un.begin() + (std::ptrdiff_t(1) << 20));
                    const std::vector<uint8_t> f = sdk_stream(part, lzma2, props, level, bs, x86);
                    const size_t k = std::min<size_t>(f.size(), 16384) / 2;
                    if (k == 0 || k > n || !std::equal(f.begin(), f.begin() + std::ptrdiff_t(k), p)) continue;
                }
                const std::vector<uint8_t> f = sdk_stream(un, lzma2, props, level, bs, x86);
                if (f.size() != n || !std::equal(f.begin(), f.end(), p)) continue;
                head.push_back(lzma2 ? 3 : 4);
                write_varint(head, un.size());
                head.insert(head.end(), props, props + (lzma2 ? 1 : 5));
                head.push_back(uint8_t(level));
                head.push_back(uint8_t((block ? 1 : 0) | (x86 ? 2 : 0)));
                data.insert(data.end(), un.begin(), un.end());
                ++segments;
                return true;
            }
        return false;
    }
    // v25 (kind 5): a run of chunks (a PNG's IDATs): the chunks' data lengths, then the segments that
    // make their data joined (`sub`'s), which installing cuts back into chunks, each with its length
    // before it, its name ("IDAT") and its CRC-32 after it, worked out again.
    void chunked(const std::vector<uint32_t>& lengths, const DeflateSkeleton& sub)
    {
        head.push_back(5);
        write_varint(head, lengths.size());
        for (const uint32_t l : lengths) write_varint(head, l);
        write_varint(head, sub.segments);
        head.insert(head.end(), sub.head.begin(), sub.head.end());
        data.insert(data.end(), sub.data.begin(), sub.data.end());
        ++segments;
    }
    // v34, under "tiff" alone (tiff_codec.hpp): a TIFF's strip made again as libtiff codes it,
    // from what it holds: kind 6, LZW (the bytes it holds' count); kind 7, PackBits (the count, then
    // the bytes of a row, each row coded alone). False where libtiff's coder does not give back the
    // strip's n bytes exactly.
    bool tiff_lzw(const uint8_t* p, size_t n, const std::vector<uint8_t>& un)
    {
        if (tiff_lzw_encode(un.data(), un.size()) != std::vector<uint8_t>(p, p + n)) return false;
        head.push_back(6);
        write_varint(head, un.size());
        data.insert(data.end(), un.begin(), un.end());
        ++segments;
        return true;
    }
    bool tiff_packbits(const uint8_t* p, size_t n, const std::vector<uint8_t>& un, size_t row)
    {
        if (row == 0 || tiff_packbits_encode(un.data(), un.size(), row) != std::vector<uint8_t>(p, p + n)) return false;
        head.push_back(7);
        write_varint(head, un.size());
        write_varint(head, row);
        data.insert(data.end(), un.begin(), un.end());
        ++segments;
        return true;
    }
    // Kind 8: a strip whose bytes were differenced (TIFF's predictor 2) before kind 2's, 6's or 7's
    // coding: its pixels carried as they are, the rows' bytes, the pixel's samples (stride), the sample's
    // form (1: 8 bits; 2: 16, little-endian; 3: 16, big-endian), then the coding's own segment, whose
    // count is the same. `un` what that coding holds (differenced): false where it is not whole rows.
    bool tiff_predicted(int kind, const std::vector<uint8_t>& un, size_t row, size_t stride, int form, const std::vector<uint8_t>& params)
    {
        std::vector<uint8_t> px = un;
        if (!tiff_unpredict(px, row, stride, form == 1 ? 1 : 2, form == 3)) return false;
        head.push_back(8);
        write_varint(head, px.size());
        write_varint(head, row);
        write_varint(head, stride);
        head.push_back(uint8_t(form));
        head.push_back(uint8_t(kind));
        write_varint(head, px.size());
        head.insert(head.end(), params.begin(), params.end());
        data.insert(data.end(), px.begin(), px.end());
        ++segments;
        return true;
    }
    // The inner bytes: the segments' count, the segments, then the data; and how long the skeleton is.
    std::vector<uint8_t> inner(size_t& skeleton) const
    {
        std::vector<uint8_t> out;
        write_varint(out, segments);
        out.insert(out.end(), head.begin(), head.end());
        skeleton = out.size();
        out.insert(out.end(), data.begin(), data.end());
        return out;
    }
};

// A file made again from its skeleton and data (inner: the skeleton's `skeleton` bytes, then the data).
// `tiff`: the recipe is "tiff" (v34), whose skeleton may hold kinds 6, 7 and 8 too.
std::vector<uint8_t> deflate_skeleton_remake(const std::vector<uint8_t>& inner, size_t skeleton, bool tiff = false)
{
    if (skeleton > inner.size()) throw std::runtime_error("a deflate skeleton longer than what holds it");
    size_t at = 0, data = skeleton;
    const std::span<const uint8_t> sk(inner.data(), skeleton);
    auto take_data = [&](uint64_t n) {
        if (n > inner.size() - data) throw std::runtime_error("a deflate skeleton asks for more data than there is");
        const size_t from = data;
        data += size_t(n);
        return from;
    };
    std::vector<uint8_t> out;
    std::function<void(uint64_t, std::vector<uint8_t>&, int)> run = [&](uint64_t count, std::vector<uint8_t>& out, int depth) {
        for (uint64_t k = 0; k < count; ++k)
        {
            if (at >= sk.size()) throw std::runtime_error("a deflate skeleton ends early");
            const uint8_t kind = sk[at++];
            const uint64_t n = sk_get_varint(sk, at);
            if (kind == 5)
            {
                // v25: a run of chunks: n chunks' lengths, then the segments of their data joined.
                if (depth > 0 || n == 0 || n > (uint64_t(1) << 24)) throw std::runtime_error("a skeleton's run of chunks that is not one");
                // (Each length takes a byte at least: a run claiming more than the skeleton has left is
                // refused before its lengths are made room for.)
                if (n > sk.size() - at) throw std::runtime_error("a deflate skeleton ends early");
                std::vector<uint64_t> lengths = std::vector<uint64_t>(size_t(n));
                uint64_t total = 0;
                for (auto& l : lengths)
                {
                    l = sk_get_varint(sk, at);
                    if (l > 0x7FFFFFFFu) throw std::runtime_error("a chunk longer than a PNG's may be");
                    total += l;
                }
                std::vector<uint8_t> joined;
                run(sk_get_varint(sk, at), joined, depth + 1);
                if (joined.size() != total) throw std::runtime_error("a run of chunks whose data is not their lengths");
                size_t from = 0;
                for (const uint64_t l : lengths)
                {
                    for (int b = 3; b >= 0; --b) out.push_back(uint8_t(l >> (8 * b)));
                    const size_t name_at = out.size();
                    for (const char c : {'I', 'D', 'A', 'T'}) out.push_back(uint8_t(c));
                    out.insert(out.end(), joined.begin() + std::ptrdiff_t(from), joined.begin() + std::ptrdiff_t(from + l));
                    from += size_t(l);
                    const uint32_t crc = crc32_of(out.data() + name_at, out.size() - name_at);
                    for (int b = 3; b >= 0; --b) out.push_back(uint8_t(crc >> (8 * b)));
                }
                continue;
            }
            if (tiff && (kind == 6 || kind == 7 || kind == 8))
            {
                // (v34) a TIFF's strip, by libtiff's coding (tiff_codec.hpp)
                auto row_of = [&]() {
                    const uint64_t r = sk_get_varint(sk, at);
                    if (r == 0 || r > (uint64_t(1) << 32)) throw std::runtime_error("a TIFF strip's rows this Sieve does not write");
                    return size_t(r);
                };
                size_t row = 0, stride = 0;
                int form = 0, coding = kind;
                std::vector<uint8_t> diff;
                if (kind == 8)
                {
                    row = row_of();
                    const uint64_t st = sk_get_varint(sk, at);
                    if (at + 2 > sk.size()) throw std::runtime_error("a deflate skeleton ends early");
                    form = sk[at++];
                    coding = sk[at++];
                    if (st == 0 || st > row || form < 1 || form > 3 || (coding != 2 && coding != 6 && coding != 7) || sk_get_varint(sk, at) != n ||
                        n % row != 0 || row % size_t(form == 1 ? 1 : 2) != 0)
                        throw std::runtime_error("a TIFF strip's differencing this Sieve does not write");
                    stride = size_t(st);
                }
                if (coding == 2)
                {
                    const uint64_t d = sk_get_varint(sk, at);
                    if (d > sk.size() - at) throw std::runtime_error("a deflate skeleton ends early");
                    diff.assign(sk.begin() + std::ptrdiff_t(at), sk.begin() + std::ptrdiff_t(at + d));
                    at += size_t(d);
                }
                const size_t prow = coding == 7 ? row_of() : 0;
                const size_t from = take_data(n);
                std::vector<uint8_t> un(inner.begin() + std::ptrdiff_t(from), inner.begin() + std::ptrdiff_t(from + n));
                if (kind == 8) tiff_predict(un, row, stride, form == 1 ? 1 : 2, form == 3);
                std::vector<uint8_t> raw;
                if (coding == 2)
                {
                    if (!preflate_join(un, diff, raw)) throw std::runtime_error("preflate could not make a deflate stream again");
                }
                else
                    raw = coding == 6 ? tiff_lzw_encode(un.data(), un.size()) : tiff_packbits_encode(un.data(), un.size(), prow);
                out.insert(out.end(), raw.begin(), raw.end());
                continue;
            }
            if (kind == 0)
            {
                if (n > sk.size() - at) throw std::runtime_error("a deflate skeleton ends early");
                out.insert(out.end(), sk.begin() + std::ptrdiff_t(at), sk.begin() + std::ptrdiff_t(at + n));
                at += size_t(n);
            }
            else if (kind == 1)
            {
                const size_t from = take_data(n);
                out.insert(out.end(), inner.begin() + std::ptrdiff_t(from), inner.begin() + std::ptrdiff_t(from + n));
            }
            else if (kind == 2)
            {
                const uint64_t d = sk_get_varint(sk, at);
                if (d > sk.size() - at) throw std::runtime_error("a deflate skeleton ends early");
                const std::vector<uint8_t> diff(sk.begin() + std::ptrdiff_t(at), sk.begin() + std::ptrdiff_t(at + d));
                at += size_t(d);
                const size_t from = take_data(n);
                const std::vector<uint8_t> un(inner.begin() + std::ptrdiff_t(from), inner.begin() + std::ptrdiff_t(from + n));
                std::vector<uint8_t> raw;
                if (!preflate_join(un, diff, raw)) throw std::runtime_error("preflate could not make a deflate stream again");
                out.insert(out.end(), raw.begin(), raw.end());
            }
            else if (kind == 3 || kind == 4)
            {
                const size_t np = kind == 3 ? 1 : 5;
                if (np + 2 > sk.size() - at) throw std::runtime_error("a skeleton ends early");
                const uint8_t* props = sk.data() + at;
                const int level = sk[at + np];
                const uint8_t flags = sk[at + np + 1];
                at += np + 2;
                if (level > 9 || (flags & ~3) || (kind == 4 && (flags & 1)) || (kind == 3 && props[0] > 40))
                    throw std::runtime_error("a skeleton's LZMA settings this Sieve does not know");
                const size_t from = take_data(n);
                const std::vector<uint8_t> un(inner.begin() + std::ptrdiff_t(from), inner.begin() + std::ptrdiff_t(from + n));
                const std::vector<uint8_t> f = sdk_stream(un, kind == 3, props, level, (flags & 1) ? lzma2_auto_block(props[0]) : 0, (flags & 2) != 0);
                out.insert(out.end(), f.begin(), f.end());
            }
            else throw std::runtime_error("a deflate skeleton's segment this Sieve does not know");
        }
    };
    run(sk_get_varint(sk, at), out, 0);
    if (at != sk.size() || data != inner.size()) throw std::runtime_error("a deflate skeleton that does not use all it is given");
    return out;
}

// A gzip of one member or more as a skeleton: each member's header and trailer as they are, its
// deflate made again by preflate. Nothing where a member is not one this reads.
std::optional<DeflateSkeleton> gzip_skeleton(const std::vector<uint8_t>& b)
{
    DeflateSkeleton s;
    size_t at = 0;
    while (at < b.size())
    {
        const size_t h = gzip_header_size(b, at);
        if (!h || b.size() < at + h + 8) return std::nullopt;
        size_t used = 0;
        if (!inflate_raw(b.data() + at + h, b.size() - at - h, &used) || at + h + used + 8 > b.size()) return std::nullopt;
        s.literal(b.data() + at, h);
        if (!s.deflated(b.data() + at + h, used)) return std::nullopt;
        s.literal(b.data() + at + h + used, 8);
        at += h + used + 8;
    }
    return s;
}

// A 7z as a skeleton: its start header, its compressed header and any block of data it cannot make
// again as they are; each block of one LZMA or LZMA2 coder (or that after 7-Zip's x86 filter) made
// again by the LZMA SDK. Nothing where the LZMA SDK cannot read it or makes no block of it again.
std::optional<DeflateSkeleton> sevenz_skeleton(const std::vector<uint8_t>& b)
{
    struct Mem
    {
        ISeekInStream vt;
        const std::vector<uint8_t>* d;
        size_t at;
    } mem{};
    mem.d = &b;
    mem.vt.Read = [](ISeekInStreamPtr pp, void* buf, size_t* size) -> SRes {
        Mem* m = (Mem*)pp;
        const size_t k = std::min(*size, m->d->size() - m->at);
        std::memcpy(buf, m->d->data() + m->at, k);
        m->at += k;
        *size = k;
        return SZ_OK;
    };
    mem.vt.Seek = [](ISeekInStreamPtr pp, Int64* pos, ESzSeek origin) -> SRes {
        Mem* m = (Mem*)pp;
        Int64 base = origin == SZ_SEEK_SET ? 0 : origin == SZ_SEEK_CUR ? Int64(m->at) : Int64(m->d->size());
        base += *pos;
        if (base < 0 || uint64_t(base) > m->d->size()) return SZ_ERROR_READ;
        m->at = size_t(base);
        *pos = base;
        return SZ_OK;
    };
    static const bool crc_ready = (CrcGenerateTable(), true);
    (void)crc_ready;
    std::vector<Byte> look_buf(size_t(1) << 18);
    CLookToRead2 look;
    LookToRead2_CreateVTable(&look, False);
    look.buf = look_buf.data();
    look.bufSize = look_buf.size();
    look.realStream = &mem.vt;
    LookToRead2_INIT(&look);
    CSzArEx db;
    SzArEx_Init(&db);
    struct Free
    {
        CSzArEx* db;
        ~Free() { SzArEx_Free(db, &kSdkAlloc); }
    } free_db{&db};
    if (SzArEx_Open(&db, &look.vt, &kSdkAlloc, &kSdkAlloc) != SZ_OK) return std::nullopt;
    struct Block
    {
        uint64_t pos, size;
        uint32_t folder;
    };
    std::vector<Block> blocks;
    for (uint32_t i = 0; i < db.db.NumFolders; ++i)
    {
        const uint32_t ps = db.db.FoStartPackStreamIndex[i];
        if (db.db.FoStartPackStreamIndex[i + 1] != ps + 1) return std::nullopt; // several packed streams (BCJ2)
        blocks.push_back({db.dataPos + db.db.PackPositions[ps], db.db.PackPositions[ps + 1] - db.db.PackPositions[ps], i});
    }
    std::sort(blocks.begin(), blocks.end(), [](const Block& x, const Block& y) { return x.pos < y.pos; });
    DeflateSkeleton s;
    uint64_t cur = 0;
    size_t remade = 0;
    for (const Block& k : blocks)
    {
        if (k.pos < cur || k.pos + k.size > b.size()) return std::nullopt;
        s.literal(b.data() + cur, size_t(k.pos - cur));
        cur = k.pos + k.size;
        CSzFolder fo;
        CSzData sd;
        sd.Data = db.db.CodersData + db.db.FoCodersOffsets[k.folder];
        sd.Size = db.db.FoCodersOffsets[k.folder + 1] - db.db.FoCodersOffsets[k.folder];
        bool done = false;
        if (SzGetNextFolderItem(&fo, &sd) == SZ_OK && (fo.NumCoders == 1 || fo.NumCoders == 2))
        {
            const CSzCoderInfo& c = fo.Coders[0];
            const bool x86 = fo.NumCoders == 2 && fo.Coders[1].MethodID == 0x03030103 && fo.Coders[1].PropsSize == 0;
            const bool lzma2 = c.MethodID == 0x21 && c.PropsSize == 1, lzma = c.MethodID == 0x030101 && c.PropsSize == 5;
            const uint64_t un_size = SzAr_GetFolderUnpackSize(&db.db, k.folder);
            if ((lzma2 || lzma) && (fo.NumCoders == 1 || x86) && un_size <= (uint64_t(1) << 32))
            {
                std::vector<uint8_t> un = std::vector<uint8_t>(size_t(un_size));
                if (SzAr_DecodeFolder(&db.db, k.folder, &look.vt, db.dataPos, un.data(), un.size(), &kSdkAlloc) == SZ_OK)
                    done = s.lzma_stream(b.data() + k.pos, size_t(k.size), un, lzma2, db.db.CodersData + db.db.FoCodersOffsets[k.folder] + c.PropsOffset, x86);
            }
        }
        if (done) ++remade;
        else s.literal(b.data() + k.pos, size_t(k.size));
    }
    if (!remade) return std::nullopt;
    s.literal(b.data() + cur, size_t(b.size() - cur));
    return s;
}

// A zip as a skeleton: everything but its entries' data as it is (local headers, data descriptors,
// the central directory, the end record), each entry's data stored or, where deflated, made again by
// preflate; an entry in any other method kept as it is too. Nothing for an encrypted entry, zip64,
// entries that overlap, or a deflate preflate cannot read.
std::optional<DeflateSkeleton> zip_skeleton(const std::vector<uint8_t>& b)
{
    auto u16 = [&](size_t at) { return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8; };
    auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
    if (b.size() < 22 || u32(0) != 0x04034b50) return std::nullopt;
    size_t eocd = std::string::npos;
    for (size_t at = b.size() - 22 + 1; at-- > 0 && b.size() - at <= 22 + 65535;)
        if (u32(at) == 0x06054b50) { eocd = at; break; }
    if (eocd == std::string::npos) return std::nullopt;
    const uint32_t count = u16(eocd + 10), cd_size = u32(eocd + 12), cd_at = u32(eocd + 16);
    if (count == 0xFFFF || cd_at == 0xFFFFFFFFu || size_t(cd_at) + cd_size > eocd) return std::nullopt;
    struct Entry { size_t data, csize; uint32_t method; };
    std::vector<Entry> es;
    for (size_t at = cd_at, k = 0; k < count; ++k)
    {
        if (at + 46 > b.size() || u32(at) != 0x02014b50) return std::nullopt;
        const uint32_t flags = u16(at + 8), method = u16(at + 10), csize = u32(at + 20), nlen = u16(at + 28), xlen = u16(at + 30), clen = u16(at + 32);
        const uint32_t local = u32(at + 42);
        if ((flags & 1) || csize == 0xFFFFFFFFu || local == 0xFFFFFFFFu) return std::nullopt;
        if (size_t(local) + 30 > b.size() || u32(local) != 0x04034b50) return std::nullopt;
        const size_t data = size_t(local) + 30 + u16(local + 26) + u16(local + 28);
        if (data + csize > b.size()) return std::nullopt;
        es.push_back({data, csize, method});
        at += 46 + nlen + xlen + clen;
    }
    std::sort(es.begin(), es.end(), [](const Entry& x, const Entry& y) { return x.data < y.data; });
    DeflateSkeleton s;
    size_t cur = 0;
    for (const Entry& e : es)
    {
        if (e.data < cur) return std::nullopt; // overlapping entries
        s.literal(b.data() + cur, e.data - cur);
        if (e.method == 8 && e.csize > 0)
        {
            if (!s.deflated(b.data() + e.data, e.csize)) return std::nullopt;
        }
        else if (e.method == 0) s.stored(b.data() + e.data, e.csize);
        else s.literal(b.data() + e.data, e.csize);
        cur = e.data + e.csize;
    }
    s.literal(b.data() + cur, b.size() - cur);
    return s;
}

// v25: a PNG as a skeleton: every chunk as it is but its IDATs, which are one run (kind 5): their
// data joined is a zlib stream, its two-byte header and what follows its deflate (the Adler-32) kept
// as they are, its deflate made again by preflate; each IDAT's CRC-32 worked out again on
// installing. Nothing where a chunk's CRC is wrong, the IDATs are not all together, or preflate
// cannot read the deflate.
bool is_png(const std::vector<uint8_t>& b)
{
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    return b.size() >= 8 + 25 && std::memcmp(b.data(), sig, 8) == 0;
}

// A tar (Archive and compressed formats, 1 November 2026): no compression, a container of headers
// and files. Its skeleton is its headers, each file's padding and its end, as they are, and each
// regular file's data stored, in order, so it is made again exactly from the skeleton and its files
// (v31's "skm", each file carried its own way: a program through the x86 filter). Nothing where it
// is not a POSIX or GNU tar (the "ustar" magic), a header's checksum is wrong, or a size runs past
// the end.
struct TarSkeleton
{
    DeflateSkeleton sk;
    std::vector<sieve::install::InMemory> members; // the regular files' data, in the tar's order
};

static bool tar_header_ok(const uint8_t* h)
{
    uint64_t sum = 0, want = 0;
    for (size_t i = 0; i < 512; ++i) sum += (i >= 148 && i < 156) ? 0x20 : h[i];
    size_t i = 148;
    while (i < 156 && h[i] == ' ') ++i;
    bool digits = false;
    for (; i < 156 && h[i] >= '0' && h[i] <= '7'; ++i) want = want * 8 + uint64_t(h[i] - '0'), digits = true;
    return digits && sum == want;
}

// v34 (8 November 2026, Edward: "make a start on listing out and implementing all formats"): a
// PDF as a skeleton and members, as v31 carries a tar ("skm"; a reader since v31 reads it): its text
// kept in the skeleton as it is; each stream filtered by /FlateDecode alone (128 bytes of deflate or
// more) made again by preflate from what it holds, which is a member; each by /DCTDecode alone with a
// /Length written as a number, a JPEG, carried as it is as a member, so it goes the way any JPEG
// goes (its brunsli form, temporary). A stream of any other filter (JBIG2, JPX, LZW, several filters)
// stays in the skeleton as it is. Nothing where no stream is opened.
struct PdfSkeleton
{
    DeflateSkeleton sk;
    std::vector<sieve::install::InMemory> members;
    uint64_t jpeg_bytes = 0, deflated = 0;
};

bool is_pdf(const std::vector<uint8_t>& b) { return b.size() >= 8 && std::memcmp(b.data(), "%PDF-", 5) == 0; }

std::optional<PdfSkeleton> pdf_skeleton(const std::vector<uint8_t>& b)
{
    if (!is_pdf(b)) return std::nullopt;
    PdfSkeleton p;
    const size_t n = b.size();
    size_t kept = 0; // the end of what the skeleton holds already
    auto member = [&](std::vector<uint8_t> bytes) {
        sieve::install::InMemory m;
        m.bytes = std::move(bytes);
        p.members.push_back(std::move(m));
    };
    for (size_t i = 0; i + 8 < n; ++i)
    {
        if (b[i] != 's' || std::memcmp(b.data() + i, "stream", 6) != 0 || (i > 0 && b[i - 1] == 'd')) continue; // (not "endstream")
        const size_t eol = b[i + 6] == '\r' && b[i + 7] == '\n' ? 2 : b[i + 6] == '\n' ? 1 : 0;
        if (!eol) continue;
        // Its dictionary: from the last "obj" before it, at most 64 KiB back, to the keyword.
        const size_t back = i > 65536 ? i - 65536 : 0;
        size_t obj = std::string::npos;
        for (size_t k = i; k >= back + 3; --k)
            if (std::memcmp(b.data() + k - 3, "obj", 3) == 0)
            {
                obj = k;
                break;
            }
        if (obj == std::string::npos || obj < kept) continue;
        const std::string dict(b.begin() + std::ptrdiff_t(obj), b.begin() + std::ptrdiff_t(i));
        if (dict.find("/Filter") == std::string::npos || dict.find("endobj") != std::string::npos) continue;
        auto only = [&](const char* name) {
            // the one filter named: "/Filter /Name" or "/Filter [/Name]", no other filter beside it
            const size_t f = dict.find("/Filter");
            size_t at = f + 7;
            while (at < dict.size() && (dict[at] == ' ' || dict[at] == '\r' || dict[at] == '\n' || dict[at] == '\t')) ++at;
            const bool array = at < dict.size() && dict[at] == '[';
            if (array)
                for (++at; at < dict.size() && (dict[at] == ' ' || dict[at] == '\r' || dict[at] == '\n'); ++at) {}
            const std::string want = std::string("/") + name;
            if (dict.compare(at, want.size(), want) != 0) return false;
            at += want.size();
            if (at < dict.size() && std::isalnum(uint8_t(dict[at]))) return false;
            while (at < dict.size() && (dict[at] == ' ' || dict[at] == '\r' || dict[at] == '\n')) ++at;
            return !array || (at < dict.size() && dict[at] == ']');
        };
        const size_t start = i + 6 + eol;
        if (only("FlateDecode"))
        {
            // zlib's two bytes, the deflate, its four bytes of Adler-32
            if (start + 6 > n || (b[start] & 0x0F) != 8 || (uint32_t(b[start]) << 8 | b[start + 1]) % 31 != 0 || (b[start + 1] & 0x20)) continue;
            size_t used = 0;
            if (!inflate_raw(b.data() + start + 2, n - start - 2, &used) || used < 128 || start + 2 + used + 4 > n) continue;
            const size_t before = p.sk.data.size();
            p.sk.literal(b.data() + kept, start + 2 - kept);
            if (!p.sk.deflated(b.data() + start + 2, used))
            {
                // (preflate could not: the stream stays in the skeleton as it is; what was written for
                // the literal before it stays, and the deflate joins the next literal)
                kept = start + 2;
                continue;
            }
            member(std::vector<uint8_t>(p.sk.data.begin() + std::ptrdiff_t(before), p.sk.data.end()));
            p.deflated += used;
            kept = start + 2 + used;
            i = kept - 1;
        }
        else if (only("DCTDecode"))
        {
            const size_t l = dict.find("/Length");
            if (l == std::string::npos) continue;
            size_t at = l + 7;
            while (at < dict.size() && dict[at] == ' ') ++at;
            uint64_t len = 0;
            size_t digits = 0;
            for (; at < dict.size() && std::isdigit(uint8_t(dict[at])) && digits < 12; ++at, ++digits) len = len * 10 + uint64_t(dict[at] - '0');
            // (a number, not a reference: "/Length 12 0 R")
            size_t look = at;
            while (look < dict.size() && dict[look] == ' ') ++look;
            if (!digits || (look < dict.size() && std::isdigit(uint8_t(dict[look]))) || len < 1024 || start + len > n || b[start] != 0xFF || b[start + 1] != 0xD8) continue;
            p.sk.literal(b.data() + kept, start - kept);
            p.sk.stored(b.data() + start, size_t(len));
            member(std::vector<uint8_t>(b.begin() + std::ptrdiff_t(start), b.begin() + std::ptrdiff_t(start + len)));
            p.jpeg_bytes += len;
            kept = start + size_t(len);
            i = kept - 1;
        }
    }
    if (p.members.empty()) return std::nullopt;
    p.sk.literal(b.data() + kept, n - kept);
    return p;
}

// v34 (8 November 2026): a TIFF whose strips or tiles are compressed (deflate, 8 or 32946;
// LZW, 5; PackBits, 32773) carried as what they hold, made again exactly ("tiff <skeleton size>
// <inner size>": DeflateSkeleton's kinds, and 6, 7 and 8, tiff_codec.hpp): every image of the file
// (its IFDs, from the first, by each one's next) walked, each strip or tile whose coding gives it back
// opened, every other byte (the header, the IFDs, strips not opened) as it is. Where the strips were
// differenced (predictor 2, 8 or 16 bits a sample, whole rows), carried undone: the pixels themselves,
// for mixing to weigh as a picture of the image's width (or its tiles').
struct TiffSkeleton
{
    DeflateSkeleton sk;
    uint32_t width = 0, pixel = 0; // the largest image's shape as carried (its tiles' width where tiled)
    uint64_t opened = 0, held = 0; // strips or tiles opened, and the bytes they hold
};

bool is_tiff(const std::vector<uint8_t>& b)
{
    return b.size() >= 8 && ((b[0] == 'I' && b[1] == 'I' && b[2] == 42 && b[3] == 0) || (b[0] == 'M' && b[1] == 'M' && b[2] == 0 && b[3] == 42));
}

std::optional<TiffSkeleton> tiff_skeleton(const std::vector<uint8_t>& b)
{
    if (!is_tiff(b)) return std::nullopt;
    const size_t n = b.size();
    const bool big = b[0] == 'M';
    auto u16 = [&](uint64_t at) -> uint32_t { return big ? uint32_t(b[size_t(at)]) << 8 | b[size_t(at) + 1] : uint32_t(b[size_t(at)]) | uint32_t(b[size_t(at) + 1]) << 8; };
    auto u32 = [&](uint64_t at) -> uint32_t { return big ? u16(at) << 16 | u16(at + 2) : u16(at) | u16(at + 2) << 16; };
    struct Unit
    {
        uint64_t at = 0, size = 0;
        uint32_t compression = 1, predictor = 1, stride = 1, bits = 8;
        uint64_t row = 0, rows = 0; // the row's bytes, and the rows it holds
    };
    std::vector<Unit> units;
    TiffSkeleton t;
    uint64_t best_area = 0;
    std::set<uint64_t> seen;
    for (uint64_t ifd = u32(4); ifd != 0 && seen.size() < 256;)
    {
        if (ifd + 2 > n || !seen.insert(ifd).second) return std::nullopt;
        const uint32_t count = u16(ifd);
        if (ifd + 2 + uint64_t(count) * 12 + 4 > n) return std::nullopt;
        uint64_t width = 0, height = 0, bits = 8, spp = 1, compression = 1, planar = 1, predictor = 1, rps = ~uint32_t(0), tw = 0, tl = 0;
        std::vector<uint64_t> offsets, counts;
        bool bad = false;
        auto values = [&](uint64_t e, std::vector<uint64_t>& v) {
            const uint32_t type = u16(e + 2), cnt = u32(e + 4);
            const uint64_t size = type == 3 ? 2 : type == 4 ? 4 : 0;
            if (!size || cnt == 0 || cnt > (1u << 24)) return void(bad = true);
            const uint64_t at = size * cnt <= 4 ? e + 8 : u32(e + 8);
            if (at + size * cnt > n) return void(bad = true);
            for (uint32_t k = 0; k < cnt; ++k) v.push_back(type == 3 ? u16(at + 2 * k) : u32(at + 4 * k));
        };
        for (uint32_t k = 0; k < count; ++k)
        {
            const uint64_t e = ifd + 2 + uint64_t(k) * 12;
            const uint32_t tag = u16(e), type = u16(e + 2);
            const uint64_t one = type == 3 ? u16(e + 8) : u32(e + 8);
            switch (tag)
            {
            case 256: width = one; break;
            case 257: height = one; break;
            case 258:
            {
                std::vector<uint64_t> v;
                values(e, v);
                if (!v.empty()) bits = v[0];
                for (const uint64_t x : v) bad = bad || x != bits;
                break;
            }
            case 259: compression = one; break;
            case 277: spp = one; break;
            case 278: rps = one; break;
            case 284: planar = one; break;
            case 317: predictor = one; break;
            case 322: tw = one; break;
            case 323: tl = one; break;
            case 273:
            case 324: values(e, offsets); break;
            case 279:
            case 325: values(e, counts); break;
            default: break;
            }
        }
        const uint64_t next = u32(ifd + 2 + uint64_t(count) * 12);
        ifd = next;
        if (bad || offsets.size() != counts.size() || offsets.empty() || width == 0 || height == 0 || spp == 0 || spp > 16 || bits == 0 || bits > 64 ||
            (planar != 1 && planar != 2) || (compression != 5 && compression != 8 && compression != 32946 && compression != 32773))
            continue;
        const bool tiled = tw != 0 || tl != 0;
        if (tiled && (tw == 0 || tl == 0 || tw > (1u << 24) || tl > (1u << 24))) continue;
        const uint64_t across = tiled ? tw : width, per = planar == 1 ? spp : 1;
        const uint64_t row = (across * per * bits + 7) / 8;
        if (row == 0 || row > (uint64_t(1) << 31)) continue;
        const uint64_t strips_per_plane = tiled ? 0 : (height + std::min<uint64_t>(rps, height) - 1) / std::min<uint64_t>(std::max<uint64_t>(rps, 1), height);
        for (size_t k = 0; k < offsets.size(); ++k)
        {
            Unit u;
            u.at = offsets[k];
            u.size = counts[k];
            u.compression = uint32_t(compression);
            u.predictor = uint32_t(predictor);
            u.stride = uint32_t(per);
            u.bits = uint32_t(bits);
            u.row = row;
            if (tiled) u.rows = tl;
            else
            {
                const uint64_t r = std::max<uint64_t>(std::min<uint64_t>(rps, height), 1), in_plane = strips_per_plane ? k % strips_per_plane : 0;
                u.rows = std::min<uint64_t>(r, height > in_plane * r ? height - in_plane * r : 0);
            }
            if (u.size == 0 || u.at > n || u.size > n - u.at || u.rows == 0) continue;
            units.push_back(u);
        }
        const uint64_t pixel = per * bits / 8;
        if (width * height > best_area && bits % 8 == 0 && pixel >= 1 && pixel <= 4 && across >= 2 && across <= (1u << 24))
        {
            best_area = width * height;
            t.width = uint32_t(across);
            t.pixel = uint32_t(pixel);
        }
    }
    std::sort(units.begin(), units.end(), [](const Unit& x, const Unit& y) { return x.at < y.at; });
    for (size_t k = 1; k < units.size(); ++k)
        if (units[k].at < units[k - 1].at + units[k - 1].size) return std::nullopt; // (overlapping strips: left as it is)
    size_t kept = 0;
    for (const Unit& u : units)
    {
        const uint8_t* p = b.data() + u.at;
        const size_t len = size_t(u.size), expect = size_t(std::min<uint64_t>(u.row * u.rows, uint64_t(1) << 31));
        const bool differenced = u.predictor == 2 && (u.bits == 8 || u.bits == 16);
        const int form = u.bits == 8 ? 1 : big ? 3 : 2;
        auto predicted = [&](int kind, const std::vector<uint8_t>& un, const std::vector<uint8_t>& params) {
            return differenced && un.size() % u.row == 0 && t.sk.tiff_predicted(kind, un, size_t(u.row), u.stride, form, params);
        };
        bool done = false;
        if (u.compression == 5)
        {
            if (auto un = tiff_lzw_decode(p, len, expect + 4096); un && tiff_lzw_encode(un->data(), un->size()) == std::vector<uint8_t>(p, p + len))
            {
                t.sk.literal(b.data() + kept, size_t(u.at) - kept);
                kept = size_t(u.at);
                done = predicted(6, *un, {}) || t.sk.tiff_lzw(p, len, *un);
                if (done) t.held += un->size();
            }
        }
        else if (u.compression == 32773)
        {
            if (auto un = tiff_packbits_decode(p, len, expect))
            {
                std::vector<uint8_t> params;
                write_varint(params, size_t(u.row));
                if (tiff_packbits_encode(un->data(), un->size(), size_t(u.row)) == std::vector<uint8_t>(p, p + len))
                {
                    t.sk.literal(b.data() + kept, size_t(u.at) - kept);
                    kept = size_t(u.at);
                    done = predicted(7, *un, params) || t.sk.tiff_packbits(p, len, *un, size_t(u.row));
                    if (done) t.held += un->size();
                }
            }
        }
        else if (len > 6 && (p[0] & 0x0F) == 8 && (uint32_t(p[0]) << 8 | p[1]) % 31 == 0 && !(p[1] & 0x20))
        {
            // zlib's two bytes, the deflate, its Adler-32 after (left in the skeleton)
            size_t used = 0;
            if (inflate_raw(p + 2, len - 2, &used) && used >= 16)
            {
                t.sk.literal(b.data() + kept, size_t(u.at) + 2 - kept);
                const std::vector<uint8_t> raw(p + 2, p + 2 + used);
                std::vector<uint8_t> un, diff;
                if (differenced && preflate_split(raw, un, diff))
                {
                    std::vector<uint8_t> params;
                    write_varint(params, diff.size());
                    params.insert(params.end(), diff.begin(), diff.end());
                    done = predicted(2, un, params);
                    if (done) t.held += un.size();
                }
                if (!done)
                {
                    const size_t before = t.sk.data.size();
                    done = t.sk.deflated(p + 2, used);
                    if (done) t.held += t.sk.data.size() - before;
                }
                if (done)
                {
                    ++t.opened;
                    kept = size_t(u.at) + 2 + used;
                }
                else
                    kept = size_t(u.at) + 2; // (the literal before it written; the stream joins the next)
                continue;
            }
        }
        if (done)
        {
            ++t.opened;
            kept = size_t(u.at + u.size);
        }
        else if (kept < u.at)
        {
            t.sk.literal(b.data() + kept, size_t(u.at) - kept);
            kept = size_t(u.at);
        }
    }
    if (t.opened == 0) return std::nullopt;
    t.sk.literal(b.data() + kept, n - kept);
    return t;
}

// v34 (8 November 2026): the zlib streams inside any file (a git pack's objects, a WOFF font's
// tables, an SWF, a game's or a program's data) found and carried as what they hold, the file made
// again exactly by "sk" (v21, which every reader since reads): each place where a zlib header
// (deflate, a window of 32 KiB or less, its check right, no preset dictionary) starts a stream that
// zlib reads to its end, its Adler-32 right, holding 64 bytes or more; its deflate made again by
// preflate, the header and the Adler-32 left as bytes. Searched on from the stream's end.
struct ZlibStreams
{
    DeflateSkeleton sk;
    uint64_t streams = 0, held = 0;
};

// A zlib stream at p: its bytes (header to Adler-32) and what it holds, counted; nothing where zlib
// does not read one to its end, or it holds over 256 MiB.
static std::optional<std::pair<size_t, uint64_t>> zlib_probe(const uint8_t* p, size_t n)
{
    z_stream z{};
    if (inflateInit2(&z, 15) != Z_OK) return std::nullopt;
    uint8_t buf[16384];
    z.next_in = const_cast<Bytef*>(p);
    z.avail_in = uInt(std::min<size_t>(n, size_t(1) << 30));
    uint64_t made = 0;
    int r = Z_OK;
    while (r == Z_OK)
    {
        z.next_out = buf;
        z.avail_out = sizeof buf;
        r = inflate(&z, Z_NO_FLUSH);
        made += sizeof buf - z.avail_out;
        if (made > (uint64_t(256) << 20)) r = Z_DATA_ERROR;
    }
    const size_t used = size_t(z.total_in);
    inflateEnd(&z);
    if (r != Z_STREAM_END) return std::nullopt;
    return std::make_pair(used, made);
}

std::optional<ZlibStreams> zlib_streams(const std::vector<uint8_t>& b)
{
    const size_t n = b.size();
    ZlibStreams z;
    size_t kept = 0;
    for (size_t i = 0; i + 8 < n; ++i)
    {
        const uint8_t c = b[i], f = b[i + 1];
        if ((c & 0x0F) != 8 || (c >> 4) > 7 || ((uint32_t(c) << 8) | f) % 31 != 0 || (f & 0x20)) continue;
        const auto got = zlib_probe(b.data() + i, n - i);
        if (!got || got->second < 64 || got->first < 8) continue;
        z.sk.literal(b.data() + kept, i + 2 - kept);
        kept = i + 2;
        const size_t before = z.sk.data.size();
        if (!z.sk.deflated(b.data() + i + 2, got->first - 6)) continue; // (left as bytes: it joins the next literal)
        z.held += z.sk.data.size() - before;
        ++z.streams;
        kept = i + got->first - 4;
        i = i + got->first - 1;
    }
    if (z.streams == 0) return std::nullopt;
    z.sk.literal(b.data() + kept, n - kept);
    return z;
}

bool is_tar(const std::vector<uint8_t>& b)
{
    return b.size() >= 1024 && std::memcmp(b.data() + 257, "ustar", 5) == 0 && tar_header_ok(b.data());
}

static std::optional<TarSkeleton> tar_skeleton(const std::vector<uint8_t>& b)
{
    if (!is_tar(b)) return std::nullopt;
    TarSkeleton t;
    size_t at = 0;
    while (b.size() - at >= 512)
    {
        const uint8_t* h = b.data() + at;
        if (std::all_of(h, h + 512, [](uint8_t c) { return c == 0; })) break; // the end
        if (!tar_header_ok(h)) return std::nullopt;
        uint64_t size = 0;
        if (h[124] & 0x80)
        {
            // (GNU's base-256, for files of 8 GiB or more: the field's other bytes, high first)
            for (size_t i = 125; i < 136; ++i)
            {
                if (size >> 55) return std::nullopt;
                size = size << 8 | h[i];
            }
        }
        else
        {
            // (Octal digits, after any spaces: older tars write "     120000 ", newer "00000120000")
            size_t i = 124;
            while (i < 136 && h[i] == ' ') ++i;
            for (; i < 136 && h[i] >= '0' && h[i] <= '7'; ++i)
            {
                if (size >> 60) return std::nullopt;
                size = size * 8 + uint64_t(h[i] - '0');
            }
        }
        const uint64_t padded = (size + 511) / 512 * 512;
        if (padded > b.size() - at - 512) return std::nullopt;
        const char type = char(h[156]);
        t.sk.literal(h, 512);
        if ((type == '0' || type == '\0' || type == '7') && size > 0)
        {
            t.sk.stored(h + 512, size_t(size));
            t.sk.literal(h + 512 + size, size_t(padded - size));
            sieve::install::InMemory in;
            in.bytes.assign(h + 512, h + 512 + size);
            t.members.push_back(std::move(in));
        }
        else t.sk.literal(h + 512, size_t(padded)); // (a folder, a link, a long name or pax's headers: as they are)
        at += 512 + size_t(padded);
    }
    t.sk.literal(b.data() + at, b.size() - at);
    return t;
}

std::optional<DeflateSkeleton> png_skeleton(const std::vector<uint8_t>& b)
{
    if (!is_png(b)) return std::nullopt;
    auto u32 = [&](size_t at) { return uint32_t(b[at]) << 24 | uint32_t(b[at + 1]) << 16 | uint32_t(b[at + 2]) << 8 | uint32_t(b[at + 3]); };
    size_t at = 8, run_from = 0, run_to = 0;
    std::vector<uint32_t> lengths;
    std::vector<uint8_t> joined;
    bool ended_run = false;
    while (at < b.size())
    {
        if (b.size() - at < 12) return std::nullopt;
        const uint32_t n = u32(at);
        if (n > 0x7FFFFFFFu || n > b.size() - at - 12) return std::nullopt;
        if (crc32_of(b.data() + at + 4, size_t(n) + 4) != u32(at + 8 + n)) return std::nullopt;
        const bool idat = std::memcmp(b.data() + at + 4, "IDAT", 4) == 0;
        if (idat)
        {
            if (ended_run) return std::nullopt; // IDATs apart
            if (lengths.empty()) run_from = at;
            lengths.push_back(n);
            joined.insert(joined.end(), b.begin() + std::ptrdiff_t(at + 8), b.begin() + std::ptrdiff_t(at + 8 + n));
            run_to = at + 12 + n;
        }
        else if (!lengths.empty()) ended_run = true;
        const bool iend = std::memcmp(b.data() + at + 4, "IEND", 4) == 0;
        at += 12 + size_t(n);
        if (iend) break;
    }
    if (lengths.empty() || joined.size() < 7) return std::nullopt;
    size_t used = 0;
    if (!inflate_raw(joined.data() + 2, joined.size() - 2, &used)) return std::nullopt;
    DeflateSkeleton sub;
    sub.literal(joined.data(), 2);
    if (!sub.deflated(joined.data() + 2, used)) return std::nullopt;
    sub.literal(joined.data() + 2 + used, joined.size() - 2 - used);
    DeflateSkeleton s;
    s.literal(b.data(), run_from);
    s.chunked(lengths, sub);
    s.literal(b.data() + run_to, b.size() - run_to);
    return s;
}

const char* xz_check_name(int id) { return id == 0 ? "none" : id == 1 ? "crc32" : id == 4 ? "crc64" : id == 10 ? "sha256" : nullptr; }

// ---- bzip2 and zstd (v19, 25 October 2026): read with their own libraries (bzip2 1.0.8, zstd
// 1.5.7, pinned in CMakeLists.txt), carried as their contents, and remade exactly where the same
// library makes the same bytes.

bool is_bz2(const std::vector<uint8_t>& b) { return b.size() >= 14 && b[0] == 'B' && b[1] == 'Z' && b[2] == 'h' && b[3] >= '1' && b[3] <= '9'; }

// What a bzip2 file holds, every stream of it (pbzip2 writes one a block), and how many streams;
// nothing if libbzip2 cannot read it whole.
std::optional<std::vector<uint8_t>> bz2_inner(const std::vector<uint8_t>& b, size_t* streams = nullptr)
{
    std::vector<uint8_t> out;
    std::vector<char> buf(1 << 20);
    size_t at = 0, n = 0;
    while (at < b.size())
    {
        if (b.size() - at < 14 || b[at] != 'B' || b[at + 1] != 'Z' || b[at + 2] != 'h') return std::nullopt; // not another stream
        bz_stream z{};
        if (BZ2_bzDecompressInit(&z, 0, 0) != BZ_OK) return std::nullopt;
        int r = BZ_OK;
        size_t fed = at;
        while (r == BZ_OK)
        {
            if (z.avail_in == 0 && fed < b.size())
            {
                const size_t take = std::min<size_t>(b.size() - fed, size_t(1) << 30);
                z.next_in = const_cast<char*>(reinterpret_cast<const char*>(b.data() + fed));
                z.avail_in = unsigned(take);
                fed += take;
            }
            z.next_out = buf.data();
            z.avail_out = unsigned(buf.size());
            r = BZ2_bzDecompress(&z);
            out.insert(out.end(), buf.data(), buf.data() + (buf.size() - z.avail_out));
            if (past_inner_limit(out.size())) r = BZ_MEM_ERROR;
            if (r == BZ_OK && z.avail_in == 0 && fed >= b.size() && z.avail_out == buf.size()) r = BZ_UNEXPECTED_EOF;
        }
        at = fed - z.avail_in;
        BZ2_bzDecompressEnd(&z);
        if (r != BZ_STREAM_END) return std::nullopt;
        ++n;
    }
    if (streams) *streams = n;
    return out;
}

// libbzip2's compressor at a block size (1 to 9), as the bzip2 program uses it.
std::vector<uint8_t> bz2_pack(const std::vector<uint8_t>& in, int level)
{
    bz_stream z{};
    if (BZ2_bzCompressInit(&z, level, 0, 30) != BZ_OK) throw std::runtime_error("libbzip2 could not start");
    std::vector<uint8_t> out;
    std::vector<char> buf(1 << 20);
    size_t fed = 0;
    int r = BZ_RUN_OK;
    for (;;)
    {
        if (z.avail_in == 0 && fed < in.size())
        {
            const size_t take = std::min<size_t>(in.size() - fed, size_t(1) << 30);
            z.next_in = const_cast<char*>(reinterpret_cast<const char*>(in.data() + fed));
            z.avail_in = unsigned(take);
            fed += take;
        }
        z.next_out = buf.data();
        z.avail_out = unsigned(buf.size());
        r = BZ2_bzCompress(&z, fed >= in.size() ? BZ_FINISH : BZ_RUN);
        out.insert(out.end(), buf.data(), buf.data() + (buf.size() - z.avail_out));
        if (r == BZ_STREAM_END) break;
        if (r != BZ_RUN_OK && r != BZ_FINISH_OK) break;
    }
    BZ2_bzCompressEnd(&z);
    if (r != BZ_STREAM_END) throw std::runtime_error("libbzip2 could not pack");
    return out;
}

bool is_zstd(const std::vector<uint8_t>& b) { return b.size() >= 9 && b[0] == 0x28 && b[1] == 0xB5 && b[2] == 0x2F && b[3] == 0xFD; }

// What a zstd file holds, every frame of it, and how many frames; nothing if libzstd cannot read
// it whole (windows up to 2 GiB are allowed, as zstd --long=31 makes).
std::optional<std::vector<uint8_t>> zstd_inner(const std::vector<uint8_t>& b, size_t* frames = nullptr)
{
    size_t n = 0;
    for (size_t at = 0; at < b.size();)
    {
        const size_t f = ZSTD_findFrameCompressedSize(b.data() + at, b.size() - at);
        if (ZSTD_isError(f) || f == 0) return std::nullopt;
        at += f;
        ++n;
    }
    ZSTD_DCtx* d = ZSTD_createDCtx();
    if (!d) return std::nullopt;
    ZSTD_DCtx_setParameter(d, ZSTD_d_windowLogMax, 31);
    std::vector<uint8_t> out, buf(ZSTD_DStreamOutSize());
    ZSTD_inBuffer in{b.data(), b.size(), 0};
    size_t r = 1;
    while (in.pos < in.size)
    {
        ZSTD_outBuffer o{buf.data(), buf.size(), 0};
        r = ZSTD_decompressStream(d, &o, &in);
        if (ZSTD_isError(r)) break;
        out.insert(out.end(), buf.data(), buf.data() + o.pos);
        if (past_inner_limit(out.size()))
        {
            r = size_t(-1); // (an error, as ZSTD_isError reads it)
            break;
        }
        if (o.pos == 0 && in.pos == in.size) break;
    }
    // (Its last output, if the output buffer was full when the input ran out.)
    for (; !ZSTD_isError(r) && r != 0;)
    {
        ZSTD_outBuffer o{buf.data(), buf.size(), 0};
        r = ZSTD_decompressStream(d, &o, &in);
        if (ZSTD_isError(r) || o.pos == 0) break;
        out.insert(out.end(), buf.data(), buf.data() + o.pos);
        if (past_inner_limit(out.size())) r = size_t(-1);
    }
    ZSTD_freeDCtx(d);
    if (ZSTD_isError(r) || r != 0) return std::nullopt;
    if (frames) *frames = n;
    return out;
}

// libzstd's compressor at a level, with the checksum and the content size written or not, as the
// zstd program (single-threaded) writes a frame; `prefix`: only that much of the input, but the frame
// as for the whole (its header and its first blocks), to test a level quickly.
std::vector<uint8_t> zstd_pack(const std::vector<uint8_t>& in, int level, bool checksum, bool size_flag, size_t prefix = SIZE_MAX)
{
    ZSTD_CCtx* c = ZSTD_createCCtx();
    if (!c) throw std::runtime_error("libzstd could not start");
    ZSTD_CCtx_setParameter(c, ZSTD_c_compressionLevel, level);
    ZSTD_CCtx_setParameter(c, ZSTD_c_checksumFlag, checksum ? 1 : 0);
    ZSTD_CCtx_setParameter(c, ZSTD_c_contentSizeFlag, size_flag ? 1 : 0);
    ZSTD_CCtx_setPledgedSrcSize(c, in.size());
    const size_t n = std::min(prefix, in.size());
    std::vector<uint8_t> out(ZSTD_compressBound(in.size()) + 64);
    ZSTD_inBuffer i{in.data(), n, 0};
    ZSTD_outBuffer o{out.data(), out.size(), 0};
    size_t r = 0;
    do
        r = ZSTD_compressStream2(c, &o, &i, n == in.size() ? ZSTD_e_end : ZSTD_e_flush);
    while (!ZSTD_isError(r) && r != 0);
    ZSTD_freeCCtx(c);
    if (ZSTD_isError(r)) throw std::runtime_error(std::string("libzstd could not pack: ") + ZSTD_getErrorName(r));
    out.resize(o.pos);
    return out;
}

// ---- lz4, brotli, lzma and lzip (v20, 25 October 2026): lz4 1.10.0 and brotli 1.2.1 pinned in
// CMakeLists.txt, lzma and lzip read by liblzma. lz4, brotli and lzma files are remade exactly where
// the library gives them back (measured: the lz4, brotli and lzma programs' files, every one tried);
// lzip's own encoder is not liblzma's, so an lzip file is carried as what it holds.

bool is_lz4(const std::vector<uint8_t>& b) { return b.size() >= 11 && b[0] == 0x04 && b[1] == 0x22 && b[2] == 0x4D && b[3] == 0x18; }

// What an lz4 file holds, every frame of it (skippable frames passed over), and how many frames;
// nothing if liblz4 cannot read it whole.
std::optional<std::vector<uint8_t>> lz4_inner(const std::vector<uint8_t>& b, size_t* frames = nullptr)
{
    LZ4F_dctx* d = nullptr;
    if (LZ4F_isError(LZ4F_createDecompressionContext(&d, LZ4F_VERSION))) return std::nullopt;
    std::vector<uint8_t> out, buf(size_t(4) << 20);
    size_t at = 0, n = 0, hint = 1;
    bool ok = true;
    while (at < b.size())
    {
        size_t src = b.size() - at, dst = buf.size();
        hint = LZ4F_decompress(d, buf.data(), &dst, b.data() + at, &src, nullptr);
        if (LZ4F_isError(hint)) { ok = false; break; }
        out.insert(out.end(), buf.data(), buf.data() + dst);
        if (past_inner_limit(out.size())) { ok = false; break; }
        at += src;
        if (hint == 0) ++n; // a frame ended
        if (src == 0 && dst == 0) { ok = false; break; }
    }
    // (Output still held when the input ran out.)
    while (ok && hint != 0)
    {
        size_t src = 0, dst = buf.size();
        hint = LZ4F_decompress(d, buf.data(), &dst, nullptr, &src, nullptr);
        if (LZ4F_isError(hint) || dst == 0) { ok = false; break; }
        out.insert(out.end(), buf.data(), buf.data() + dst);
        if (past_inner_limit(out.size())) { ok = false; break; }
        if (hint == 0) ++n;
    }
    LZ4F_freeDecompressionContext(d);
    if (!ok || hint != 0 || n == 0) return std::nullopt;
    if (frames) *frames = n;
    return out;
}

// One lz4 frame as liblz4 makes it, as the lz4 program does: its level (above 2, LZ4 HC; 0 to 2,
// the fast coder; below 0, faster still), the largest block (4: 64 KiB to 7: 4 MiB), blocks linked
// or not, and the three checks/sizes written or not.
std::vector<uint8_t> lz4_pack(const std::vector<uint8_t>& in, int level, int block, bool linked, bool block_sum, bool content_sum, bool size_flag)
{
    LZ4F_preferences_t p{};
    p.frameInfo.blockSizeID = LZ4F_blockSizeID_t(block);
    p.frameInfo.blockMode = linked ? LZ4F_blockLinked : LZ4F_blockIndependent;
    p.frameInfo.contentChecksumFlag = content_sum ? LZ4F_contentChecksumEnabled : LZ4F_noContentChecksum;
    p.frameInfo.blockChecksumFlag = block_sum ? LZ4F_blockChecksumEnabled : LZ4F_noBlockChecksum;
    p.frameInfo.contentSize = size_flag ? in.size() : 0;
    p.compressionLevel = level;
    std::vector<uint8_t> out(LZ4F_compressFrameBound(in.size(), &p));
    const size_t n = LZ4F_compressFrame(out.data(), out.size(), in.data(), in.size(), &p);
    if (LZ4F_isError(n)) throw std::runtime_error(std::string("liblz4 could not pack: ") + LZ4F_getErrorName(n));
    out.resize(n);
    return out;
}

// What a brotli file holds; nothing if it is not one stream that ends where the file does. (Brotli
// has no mark of its own: only a file named .br is tried.)
std::optional<std::vector<uint8_t>> brotli_inner(const std::vector<uint8_t>& b)
{
    BrotliDecoderState* d = BrotliDecoderCreateInstance(nullptr, nullptr, nullptr);
    if (!d) return std::nullopt;
    std::vector<uint8_t> out, buf(size_t(1) << 20);
    const uint8_t* next_in = b.data();
    size_t avail_in = b.size();
    BrotliDecoderResult r = BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT;
    while (r == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT)
    {
        uint8_t* next_out = buf.data();
        size_t avail_out = buf.size();
        r = BrotliDecoderDecompressStream(d, &avail_in, &next_in, &avail_out, &next_out, nullptr);
        out.insert(out.end(), buf.data(), next_out);
        if (past_inner_limit(out.size())) r = BROTLI_DECODER_RESULT_ERROR;
    }
    BrotliDecoderDestroyInstance(d);
    if (r != BROTLI_DECODER_RESULT_SUCCESS || avail_in != 0) return std::nullopt;
    return out;
}

// A brotli stream's window, from its first bits (10 to 24); 0 for the large window or none.
int brotli_window(const std::vector<uint8_t>& b)
{
    if (b.empty()) return 0;
    const uint32_t v = b[0] | (b.size() > 1 ? uint32_t(b[1]) << 8 : 0);
    if (!(v & 1)) return 16;
    const uint32_t n = (v >> 1) & 7;
    if (n) return int(17 + n);
    const uint32_t m = (v >> 4) & 7;
    if (m == 1) return 0; // the large window (an extension the brotli program does not write by default)
    return m ? int(8 + m) : 17;
}

// Brotli as its library makes it, as the brotli program does: one stream at a quality (0 to 11) and
// window (10 to 24), the generic mode, the input's size given beforehand. `against`: stop, and return
// what was made so far, at the first byte that is not that file's (a quality is ruled out quickly).
std::vector<uint8_t> brotli_pack(const std::vector<uint8_t>& in, int quality, int window, const std::vector<uint8_t>* against = nullptr)
{
    BrotliEncoderState* e = BrotliEncoderCreateInstance(nullptr, nullptr, nullptr);
    if (!e) throw std::runtime_error("brotli could not start");
    BrotliEncoderSetParameter(e, BROTLI_PARAM_QUALITY, uint32_t(quality));
    BrotliEncoderSetParameter(e, BROTLI_PARAM_LGWIN, uint32_t(window));
    BrotliEncoderSetParameter(e, BROTLI_PARAM_MODE, BROTLI_MODE_GENERIC);
    BrotliEncoderSetParameter(e, BROTLI_PARAM_SIZE_HINT, uint32_t(std::min<size_t>(in.size(), 1u << 30)));
    std::vector<uint8_t> out;
    const uint8_t* next_in = in.data();
    size_t avail_in = in.size();
    bool ok = true;
    for (;;)
    {
        size_t avail_out = 0;
        if (!BrotliEncoderCompressStream(e, BROTLI_OPERATION_FINISH, &avail_in, &next_in, &avail_out, nullptr, nullptr)) { ok = false; break; }
        size_t got = 0;
        const uint8_t* o = BrotliEncoderTakeOutput(e, &got);
        out.insert(out.end(), o, o + got);
        if (against && (out.size() > against->size() || !std::equal(out.begin(), out.end(), against->begin()))) break;
        if (BrotliEncoderIsFinished(e) && !BrotliEncoderHasMoreOutput(e)) break;
    }
    BrotliEncoderDestroyInstance(e);
    if (!ok) throw std::runtime_error("brotli could not pack");
    return out;
}

// An .lzma file (LZMA_Alone, as the lzma program writes): its properties byte and dictionary, then
// its size (all ones: not given, the stream marking its own end).
bool is_lzma_alone(const std::vector<uint8_t>& b) { return b.size() >= 14 && b[0] < 225 && b[1] == 0 && b[2] < 0x80; }

std::optional<std::vector<uint8_t>> liblzma_inner(const std::vector<uint8_t>& b, bool lzip)
{
    lzma_stream z = LZMA_STREAM_INIT;
    if ((lzip ? lzma_lzip_decoder(&z, UINT64_MAX, LZMA_CONCATENATED) : lzma_alone_decoder(&z, UINT64_MAX)) != LZMA_OK) return std::nullopt;
    std::vector<uint8_t> out, buf(size_t(1) << 20);
    z.next_in = b.data();
    z.avail_in = b.size();
    lzma_ret r = LZMA_OK;
    while (r == LZMA_OK)
    {
        z.next_out = buf.data();
        z.avail_out = buf.size();
        r = lzma_code(&z, LZMA_FINISH);
        out.insert(out.end(), buf.data(), buf.data() + (buf.size() - z.avail_out));
        if (past_inner_limit(out.size())) r = LZMA_MEMLIMIT_ERROR;
    }
    const bool whole = r == LZMA_STREAM_END && z.avail_in == 0;
    lzma_end(&z);
    if (!whole) return std::nullopt;
    return out;
}

bool is_lzip(const std::vector<uint8_t>& b) { return b.size() >= 26 && b[0] == 'L' && b[1] == 'Z' && b[2] == 'I' && b[3] == 'P' && b[4] == 1; }

// An .lzma file as liblzma makes it, as the lzma program does, at a preset.
std::vector<uint8_t> lzma_alone_pack(const std::vector<uint8_t>& in, uint32_t preset)
{
    lzma_options_lzma opt{};
    if (lzma_lzma_preset(&opt, preset)) throw std::runtime_error("liblzma has no such preset");
    lzma_stream z = LZMA_STREAM_INIT;
    if (lzma_alone_encoder(&z, &opt) != LZMA_OK) throw std::runtime_error("liblzma could not start");
    std::vector<uint8_t> out(in.size() + in.size() / 2 + 4096);
    z.next_in = in.data();
    z.avail_in = in.size();
    z.next_out = out.data();
    z.avail_out = out.size();
    lzma_ret r = LZMA_OK;
    while (r == LZMA_OK)
    {
        if (z.avail_out == 0)
        {
            const size_t had = out.size();
            out.resize(had * 2);
            z.next_out = out.data() + had;
            z.avail_out = out.size() - had;
        }
        r = lzma_code(&z, LZMA_FINISH);
    }
    const size_t pos = size_t(z.next_out - out.data());
    lzma_end(&z);
    if (r != LZMA_STREAM_END) throw std::runtime_error("liblzma could not pack");
    out.resize(pos);
    return out;
}

} // namespace

// Whether every word of a recipe after its name is a number as the packer writes one: digits alone,
// no leading zero, one space between (the oracle's 0|[1-9][0-9]*); sscanf("%llu") alone takes "+300",
// "0300" and leading spaces (review, 9 November 2026). The first `signed_words` may begin with a minus
// (pngr's filter and strategy, -1 for none); `suffix` may end the first word (lzma's 9e).
static bool plain_words(const std::string& recipe, int signed_words = 0, char suffix = 0)
{
    const size_t start = recipe.find(' ');
    if (start == std::string::npos || start + 1 >= recipe.size()) return false;
    int word = 0;
    for (size_t i = start + 1; i <= recipe.size(); ++word)
    {
        const size_t end = std::min(recipe.find(' ', i), recipe.size());
        std::string w = recipe.substr(i, end - i);
        if (word < signed_words && w.size() > 1 && w[0] == '-') w.erase(0, 1);
        if (word == 0 && suffix && !w.empty() && w.back() == suffix) w.pop_back();
        if (w.empty() || w.find_first_not_of("0123456789") != std::string::npos || (w.size() > 1 && w[0] == '0')) return false;
        if (end == recipe.size()) return true;
        i = end + 1;
    }
    return false;
}

std::vector<uint8_t> remake_archive(const std::string& recipe, const std::vector<uint8_t>& inner)
{
    {
        const std::string name = recipe.substr(0, recipe.find(' '));
        // lz4's level may be negative (liblz4's fast levels, as `lz4 --fast=N` writes them), so its first
        // word may carry a minus as pngr's first two may (review 6, P1).
        static const char* const kNumbers[] = {"jbr", "gif", "flac", "skr", "pmp", "pcx", "tiff", "sk", "br", "bz2"};
        const bool numbers = std::find_if(std::begin(kNumbers), std::end(kNumbers), [&](const char* n) { return name == n; }) != std::end(kNumbers);
        if ((numbers && !plain_words(recipe)) || (name == "pngr" && !plain_words(recipe, 2)) || (name == "lz4" && !plain_words(recipe, 1)) ||
            (name == "lzma" && !plain_words(recipe, 0, 'e')))
            throw std::runtime_error("a recipe with a number not written as Sieve writes one: " + recipe);
    }
    if (recipe.rfind("jbr ", 0) == 0)
    {
        // "jbr <form size>" (v32): a JPEG made again from its brunsli form.
        unsigned long long size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "jbr %llu%c", &size, &extra) != 1 || size != inner.size())
            throw std::runtime_error("a JPEG's recipe this Sieve does not know: " + recipe);
        return brunsli_to_jpeg(inner);
    }
    if (recipe.rfind("gif ", 0) == 0)
    {
        // "gif <sub-block size> <skeleton size> <inner size>" (v34): a GIF made again from its
        // skeleton and its frames' colour indices, each frame's LZW coded as compress codes it (gif_lzw.hpp).
        // (each number as the packer writes one, digits alone and no leading zero, as the oracle reads
        // it: sscanf alone took "+255". Review, 6 November 2026.)
        const bool plain = plain_words(recipe);
        unsigned long long block = 0, skeleton = 0, size = 0;
        char extra = 0;
        if (!plain || std::sscanf(recipe.c_str(), "gif %llu %llu %llu%c", &block, &skeleton, &size, &extra) != 3 || size != inner.size() || block < 1 || block > 255 ||
            skeleton > size)
            throw std::runtime_error("a GIF's recipe this Sieve does not know: " + recipe);
        return gif_remake(inner, size_t(skeleton), size_t(block));
    }
    if (recipe.rfind("flac ", 0) == 0)
    {
        // "flac <skeleton size> <inner size>" (v34): a WAV made again from its samples, as FLAC
        // codes them, and its skeleton (flac_wav.hpp). Each number digits alone, no leading zero.
        const bool plain = plain_words(recipe);
        unsigned long long skeleton = 0, size = 0;
        char extra = 0;
        if (!plain || std::sscanf(recipe.c_str(), "flac %llu %llu%c", &skeleton, &size, &extra) != 2 || size != inner.size() || skeleton < 12 || skeleton >= size)
            throw std::runtime_error("a WAV's recipe this Sieve does not know: " + recipe);
        return wav_remake(inner, size_t(skeleton), [](size_t n) { return past_inner_limit(n); });
    }
    if (recipe.rfind("pngr ", 0) == 0)
    {
        // "pngr <filter> <strategy> <split> <head size> <inner size>" (v32): a PNG
        // re-saved at its smallest, from its head and its rows unfiltered (png_resave.hpp).
        int filter = 0, strategy = 0;
        unsigned long long split = 0, head = 0, size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "pngr %d %d %llu %llu %llu%c", &filter, &strategy, &split, &head, &size, &extra) != 5 || size != inner.size())
            throw std::runtime_error("a PNG's recipe this Sieve does not know: " + recipe);
        return png_resave_make(inner, filter, strategy, split, head);
    }
    if (recipe.rfind("stb ", 0) == 0)
    {
        // "stb <level> <filter> <width> <height> <components> <inner size>" (v25): a PNG stb_image_write
        // made, made again from its pixels by the same.
        int level = 0, filter = 0, w = 0, h = 0, c = 0;
        unsigned long long size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "stb %d %d %d %d %d %llu%c", &level, &filter, &w, &h, &c, &size, &extra) != 6 || level < 0 || level > 9 ||
            filter < -1 || filter > 4 || w < 1 || h < 1 || c < 1 || c > 4 || size != inner.size() || uint64_t(w) * uint64_t(h) * uint64_t(c) != size)
            throw std::runtime_error("a PNG's recipe this Sieve does not know: " + recipe);
        const std::string png = stb_png(inner, w, h, c, level, filter);
        return std::vector<uint8_t>(png.begin(), png.end());
    }
    if (recipe.rfind("skr ", 0) == 0)
    {
        // "skr <skeleton size> <row bytes> <pixel bytes> <rows> <inner size>" (v32): a PNG
        // made again exactly from its skeleton, its rows carried unfiltered: filtered again by their
        // filter bytes, then made as "sk" makes it (png_resave.hpp).
        unsigned long long skeleton = 0, size = 0, n = 0, bpp = 0, h = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "skr %llu %llu %llu %llu %llu%c", &skeleton, &n, &bpp, &h, &size, &extra) != 5 || size != inner.size())
            throw std::runtime_error("an unfiltered PNG's recipe this Sieve does not know: " + recipe);
        return deflate_skeleton_remake(png_unfiltered_sk_inner(inner, skeleton, n, bpp, h), size_t(skeleton));
    }
    if (recipe.rfind("pmp ", 0) == 0)
    {
        // "pmp <inner size>" (v34): an MP3 made again from packMP3's form of it (mp3_glue.hpp).
        unsigned long long size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "pmp %llu%c", &size, &extra) != 1 || size != inner.size())
            throw std::runtime_error("an MP3's recipe this Sieve does not know: " + recipe);
        std::vector<uint8_t> mp3 = pmp_to_mp3(inner);
        if (past_inner_limit(mp3.size())) throw std::runtime_error("an MP3 larger than this install allows");
        return mp3;
    }
    if (recipe.rfind("pcx ", 0) == 0)
    {
        // "pcx <skeleton size> <inner size>" (v34): a PCX made again from its pixels, its planes
        // interleaved, and its header (pcx_rle.hpp).
        unsigned long long skeleton = 0, size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "pcx %llu %llu%c", &skeleton, &size, &extra) != 2 || size != inner.size() || skeleton > size)
            throw std::runtime_error("a PCX's recipe this Sieve does not know: " + recipe);
        return pcx_remake(inner, size_t(skeleton));
    }
    if (recipe.rfind("tiff ", 0) == 0)
    {
        // "tiff <skeleton size> <inner size>" (v34): a TIFF made again from its skeleton and what
        // its strips hold, as "sk" with kinds 6, 7 and 8 (tiff_codec.hpp).
        unsigned long long skeleton = 0, size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "tiff %llu %llu%c", &skeleton, &size, &extra) != 2 || size != inner.size() || skeleton > size)
            throw std::runtime_error("a TIFF's recipe this Sieve does not know: " + recipe);
        return deflate_skeleton_remake(inner, size_t(skeleton), true);
    }
    if (recipe.rfind("sk ", 0) == 0)
    {
        // "sk <skeleton size> <inner size>" (v21): a gzip, zip or 7z made again from its skeleton and the
        // data it holds, its deflate streams by preflate.
        unsigned long long skeleton = 0, size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "sk %llu %llu%c", &skeleton, &size, &extra) != 2 || size != inner.size() || skeleton > size)
            throw std::runtime_error("a deflate recipe this Sieve does not know: " + recipe);
        return deflate_skeleton_remake(inner, size_t(skeleton));
    }
    if (recipe.rfind("lz4 ", 0) == 0)
    {
        // "lz4 <level> <block size 4-7> <linked 0|1> <block checksum 0|1> <content checksum 0|1>
        // <content size 0|1> <inner size>" (v20): one frame, as the lz4 program writes it.
        int level = 0, block = 0, linked = 0, bsum = 0, csum = 0, sflag = 0;
        unsigned long long size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "lz4 %d %d %d %d %d %d %llu%c", &level, &block, &linked, &bsum, &csum, &sflag, &size, &extra) != 7 ||
            level < -65537 || level > 12 || block < 4 || block > 7 || (linked | bsum | csum | sflag) & ~1 || size != inner.size())
            throw std::runtime_error("an lz4 recipe this Sieve does not know: " + recipe);
        return lz4_pack(inner, level, block, linked != 0, bsum != 0, csum != 0, sflag != 0);
    }
    if (recipe.rfind("br ", 0) == 0)
    {
        // "br <quality 0-11> <window 10-24> <inner size>" (v20): brotli 1.2.1, as the brotli program writes.
        int quality = 0, window = 0;
        unsigned long long size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "br %d %d %llu%c", &quality, &window, &size, &extra) != 3 || quality < 0 || quality > 11 || window < 10 ||
            window > 24 || size != inner.size())
            throw std::runtime_error("a brotli recipe this Sieve does not know: " + recipe);
        return brotli_pack(inner, quality, window);
    }
    if (recipe.rfind("lzma ", 0) == 0)
    {
        // "lzma <preset>[e] <inner size>" (v20): liblzma's LZMA_Alone encoder, as the lzma program writes.
        char preset[8] = {0};
        unsigned long long size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "lzma %7s %llu%c", preset, &size, &extra) != 2 || size != inner.size())
            throw std::runtime_error("an lzma recipe this Sieve does not know: " + recipe);
        const std::string ps(preset);
        if (ps.empty() || ps[0] < '0' || ps[0] > '9' || ps.size() > 2 || (ps.size() == 2 && ps[1] != 'e'))
            throw std::runtime_error("an lzma preset this Sieve does not know: " + recipe);
        return lzma_alone_pack(inner, uint32_t(ps[0] - '0') | (ps.size() == 2 ? LZMA_PRESET_EXTREME : 0));
    }
    if (recipe.rfind("bz2 ", 0) == 0)
    {
        // "bz2 <block size> <inner size>" (v19): libbzip2 1.0.8, as the bzip2 program writes one stream.
        int level = 0;
        unsigned long long size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "bz2 %d %llu%c", &level, &size, &extra) != 2 || level < 1 || level > 9 || size != inner.size())
            throw std::runtime_error("a bzip2 recipe this Sieve does not know: " + recipe);
        return bz2_pack(inner, level);
    }
    if (recipe.rfind("zst ", 0) == 0)
    {
        // "zst <libzstd version> <level> <checksum 0|1> <content size 0|1> <inner size>" (v19): remade
        // only by the version that made it, the one this Sieve was built with.
        char version[32] = {0};
        int level = 0, checksum = 0, size_flag = 0;
        unsigned long long size = 0;
        char extra = 0;
        if (std::sscanf(recipe.c_str(), "zst %31s %d %d %d %llu%c", version, &level, &checksum, &size_flag, &size, &extra) != 5 ||
            level < ZSTD_minCLevel() || level > ZSTD_maxCLevel() || checksum < 0 || checksum > 1 || size_flag < 0 || size_flag > 1 || size != inner.size())
            throw std::runtime_error("a zstd recipe this Sieve does not know: " + recipe);
        if (std::string(version) != ZSTD_versionString())
            throw std::runtime_error(std::string("a zstd file made with libzstd ") + version + ", which only that version remakes exactly; this Sieve has " +
                                     ZSTD_versionString());
        return zstd_pack(inner, level, checksum != 0, size_flag != 0);
    }
    if (recipe.rfind("gz ", 0) == 0)
    {
        // "gz <level> <memory level> <header in hex> <inner size>" (v17): the header as it was, the
        // deflate made again by zlib, then the CRC-32 and the length, little-endian.
        char hexbuf[8192] = {0};
        int level = 0, mem = 0;
        unsigned long long size = 0;
        char extra = 0;
        if (recipe.size() > 8000 || std::sscanf(recipe.c_str(), "gz %d %d %8191s %llu%c", &level, &mem, hexbuf, &size, &extra) != 4 || level < 1 ||
            level > 9 || mem < 1 || mem > 9 || size != inner.size())
            throw std::runtime_error("a gzip recipe this Sieve does not know: " + recipe.substr(0, 80));
        const std::string hx(hexbuf);
        if (hx.size() < 20 || hx.size() % 2 || hx.find_first_not_of("0123456789abcdef") != std::string::npos)
            throw std::runtime_error("a gzip recipe's header is not hex");
        std::vector<uint8_t> out;
        for (size_t i = 0; i < hx.size(); i += 2) out.push_back(uint8_t(std::stoul(hx.substr(i, 2), nullptr, 16)));
        const std::vector<uint8_t> d = deflate_raw(inner, level, mem);
        out.insert(out.end(), d.begin(), d.end());
        const uint32_t crc = crc32_of(inner.data(), inner.size()), len = uint32_t(inner.size());
        for (int k = 0; k < 4; ++k) out.push_back(uint8_t(crc >> (8 * k)));
        for (int k = 0; k < 4; ++k) out.push_back(uint8_t(len >> (8 * k)));
        return out;
    }
    // "xz <preset>[e] <check> <inner size>": liblzma's single-call encoder, as xz writes one stream.
    char kind[8] = {0}, preset[8] = {0}, check[8] = {0};
    unsigned long long size = 0;
    char extra = 0;
    if (std::sscanf(recipe.c_str(), "%7s %7s %7s %llu%c", kind, preset, check, &size, &extra) != 4 || std::string(kind) != "xz" || size != inner.size())
        throw std::runtime_error("an archive's recipe this Sieve does not know: " + recipe);
    const std::string ps(preset), cs(check);
    if (ps.empty() || ps[0] < '0' || ps[0] > '9' || (ps.size() == 2 && ps[1] != 'e') || ps.size() > 2)
        throw std::runtime_error("an xz preset this Sieve does not know: " + recipe);
    const uint32_t level = uint32_t(ps[0] - '0') | (ps.size() == 2 ? LZMA_PRESET_EXTREME : 0);
    int id = -1;
    for (const int c : {0, 1, 4, 10})
        if (cs == xz_check_name(c)) id = c;
    if (id < 0) throw std::runtime_error("an xz check this Sieve does not know: " + recipe);
    // The streaming encoder, as the xz program uses: the single-call one writes each block's sizes
    // in its header, which xz does not, so its files would not come out the same.
    lzma_stream z = LZMA_STREAM_INIT;
    if (lzma_easy_encoder(&z, level, lzma_check(id)) != LZMA_OK) throw std::runtime_error("liblzma could not remake an xz file");
    std::vector<uint8_t> out(lzma_stream_buffer_bound(inner.size()));
    z.next_in = inner.data();
    z.avail_in = inner.size();
    z.next_out = out.data();
    z.avail_out = out.size();
    const lzma_ret r = lzma_code(&z, LZMA_FINISH);
    const size_t pos = out.size() - z.avail_out;
    lzma_end(&z);
    if (r != LZMA_STREAM_END) throw std::runtime_error("liblzma could not remake an xz file");
    out.resize(pos);
    return out;
}

namespace {

// The recipe that remakes an xz file exactly from what it holds ("xz 6 crc64"), or "" if none does:
// the presets whose dictionary is the one its first block names, each with and without extreme.
std::string xz_recipe(const std::vector<uint8_t>& b, const std::vector<uint8_t>& inner)
{
    const timings::Scope t("pack.archives.recipe");
    const char* check = xz_check_name(b[7]);
    if (b[6] != 0 || !check) return "";
    // The first block's header: its filters, the last LZMA2's dictionary byte.
    uint32_t dict = 0;
    {
        size_t at = 12;
        const size_t hsize = (size_t(b[at]) + 1) * 4;
        const uint8_t flags = b[at + 1];
        size_t p = at + 2;
        auto vli = [&]() {
            uint64_t v = 0;
            for (int k = 0; k < 9 && p < at + hsize; ++k)
            {
                const uint8_t c = b[p++];
                v |= uint64_t(c & 0x7F) << (7 * k);
                if (!(c & 0x80)) break;
            }
            return v;
        };
        if (b[at] != 0 && at + hsize <= b.size())
        {
            if (flags & 0x40) vli();
            if (flags & 0x80) vli();
            for (int f = 0; f <= (flags & 3); ++f)
            {
                const uint64_t id = vli(), n = vli();
                if (id == 0x21 && n == 1 && p < b.size() && b[p] <= 40) dict = b[p] == 40 ? 0xFFFFFFFFu : (2u | (b[p] & 1u)) << (b[p] / 2 + 11);
                p += size_t(n);
            }
        }
    }
    static const uint32_t preset_dict[10] = {1u << 18, 1u << 20, 1u << 21, 1u << 22, 1u << 22, 1u << 23, 1u << 23, 1u << 24, 1u << 25, 1u << 26};
    for (const int level : {6, 9, 5, 7, 8, 4, 3, 2, 1, 0})
        for (const bool extreme : {false, true})
        {
            if (dict && preset_dict[level] != dict) continue;
            const std::string recipe = "xz " + std::to_string(level) + (extreme ? "e" : "") + " " + check + " " + std::to_string(inner.size());
            if (remake_archive(recipe, inner) == b) return recipe;
        }
    return "";
}

// The recipe that remakes a gzip file exactly ("gz <level> <memory level> <its header in hex>"),
// or "" if zlib at no level gives its deflate back: the header is kept as it is, the deflate made
// again and its CRC and length after it.
std::string gzip_recipe(const std::vector<uint8_t>& b, const std::vector<uint8_t>& inner)
{
    const timings::Scope t("pack.archives.recipe");
    const size_t h = gzip_header_size(b);
    if (!h || b.size() - h < 8) return "";
    const std::span<const uint8_t> stream(b.data() + h, b.size() - h - 8);
    for (const int level : {6, 9, 1, 2, 3, 4, 5, 7, 8})
        for (const int mem : {8, 9})
            if (deflate_raw_gives(inner, level, mem, stream))
                return "gz " + std::to_string(level) + " " + std::to_string(mem) + " " + hex_of(std::span<const uint8_t>(b.data(), h)) + " " + std::to_string(inner.size());
    return "";
}

// The recipe that remakes a bzip2 file exactly ("bz2 9 <size>"), or "" if libbzip2 does not give it
// back: one stream, at the block size its header names.
std::string bz2_recipe(const std::vector<uint8_t>& b, const std::vector<uint8_t>& inner, size_t streams)
{
    const timings::Scope t("pack.archives.recipe");
    if (streams != 1) return "";
    const int level = b[3] - '0';
    if (bz2_pack(inner, level) != b) return "";
    return "bz2 " + std::to_string(level) + " " + std::to_string(inner.size());
}

// The recipe that remakes a zstd file exactly ("zst 1.5.7 3 1 1 <size>"), or "" if no level of this
// libzstd gives it back: one frame, its checksum and content size as its header says, each level
// tried first on the frame's start (its header and first 128 KiB), and in full only where that
// matches.
std::string zstd_recipe(const std::vector<uint8_t>& b, const std::vector<uint8_t>& inner, size_t frames)
{
    const timings::Scope t("pack.archives.recipe");
    if (frames != 1) return "";
    ZSTD_frameHeader h{};
    if (ZSTD_getFrameHeader(&h, b.data(), b.size()) != 0 || h.frameType != ZSTD_frame || h.dictID != 0) return "";
    const bool checksum = h.checksumFlag != 0, size_flag = h.frameContentSize != ZSTD_CONTENTSIZE_UNKNOWN;
    if (size_flag && h.frameContentSize != inner.size()) return "";
    std::vector<int> levels = {3, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22};
    for (int l = -1; l >= -7; --l) levels.push_back(l);
    constexpr size_t kStart = size_t(128) << 10;
    for (const int level : levels)
    {
        if (inner.size() > kStart)
        {
            const std::vector<uint8_t> start = zstd_pack(inner, level, checksum, size_flag, kStart);
            if (start.size() > b.size() || !std::equal(start.begin(), start.end(), b.begin())) continue;
        }
        if (zstd_pack(inner, level, checksum, size_flag) == b)
            return std::string("zst ") + ZSTD_versionString() + " " + std::to_string(level) + " " + (checksum ? "1" : "0") + " " + (size_flag ? "1" : "0") +
                   " " + std::to_string(inner.size());
    }
    return "";
}

// The recipe that remakes an lz4 file exactly ("lz4 1 7 0 0 1 0 <size>"), or "" if no level of
// liblz4 gives it back: one frame, its settings as its header says, each level tried first on the
// frame's first block, and in full only where that matches.
std::string lz4_recipe(const std::vector<uint8_t>& b, const std::vector<uint8_t>& inner, size_t frames)
{
    const timings::Scope t("pack.archives.recipe");
    if (frames != 1 || b.size() < 7) return "";
    const uint8_t flg = b[4], bd = b[5];
    if ((flg >> 6) != 1 || (flg & 0x03) || (bd & 0x8F)) return ""; // version 01, no dictionary, reserved bits clear
    const int block = (bd >> 4) & 7;
    if (block < 4) return "";
    const bool linked = !(flg & 0x20), bsum = (flg & 0x10) != 0, sflag = (flg & 0x08) != 0, csum = (flg & 0x04) != 0;
    const size_t head = sflag ? 15 : 7;
    if (b.size() < head + 4) return "";
    // The first block: its 4-byte size (the top bit: stored as it is) and its bytes.
    const uint32_t first = (uint32_t(b[head]) | uint32_t(b[head + 1]) << 8 | uint32_t(b[head + 2]) << 16 | uint32_t(b[head + 3]) << 24) & 0x7FFFFFFFu;
    const size_t block_bytes = size_t(64) << (2 * (block - 4)) << 10;
    std::vector<int> levels = {1, 9, 12, 3, 4, 5, 6, 7, 8, 10, 11};
    for (int l = -1; l >= -16; --l) levels.push_back(l);
    for (const int level : levels)
    {
        if (inner.size() > block_bytes && first > 0 && head + 4 + first <= b.size())
        {
            const std::vector<uint8_t> part(inner.begin(), inner.begin() + std::ptrdiff_t(block_bytes));
            const std::vector<uint8_t> f = lz4_pack(part, level, block, linked, false, false, false);
            if (f.size() < 7 + 4 + first || !std::equal(f.begin() + 7, f.begin() + 7 + 4 + std::ptrdiff_t(first), b.begin() + std::ptrdiff_t(head))) continue;
        }
        if (lz4_pack(inner, level, block, linked, bsum, csum, sflag) == b)
            return "lz4 " + std::to_string(level) + " " + std::to_string(block) + " " + (linked ? "1" : "0") + " " + (bsum ? "1" : "0") + " " +
                   (csum ? "1" : "0") + " " + (sflag ? "1" : "0") + " " + std::to_string(inner.size());
    }
    return "";
}

// The recipe that remakes a brotli file exactly ("br 11 22 <size>"), or "" if no quality gives it
// back: its window from its first bits, each quality stopped at its first byte that differs.
std::string brotli_recipe(const std::vector<uint8_t>& b, const std::vector<uint8_t>& inner)
{
    const timings::Scope t("pack.archives.recipe");
    const int window = brotli_window(b);
    if (window < 10 || window > 24) return "";
    for (const int q : {11, 9, 5, 6, 4, 10, 7, 8, 3, 2, 1, 0})
        if (brotli_pack(inner, q, window, &b) == b) return "br " + std::to_string(q) + " " + std::to_string(window) + " " + std::to_string(inner.size());
    return "";
}

// The recipe that remakes an .lzma file exactly ("lzma 6 <size>"), or "" if no preset of liblzma
// does: the presets whose dictionary is the one its header names, each with and without extreme.
std::string lzma_recipe(const std::vector<uint8_t>& b, const std::vector<uint8_t>& inner)
{
    const timings::Scope t("pack.archives.recipe");
    if (b.size() < 13 || b[0] != 0x5D) return ""; // lc 3, lp 0, pb 2: every preset's
    const uint32_t dict = uint32_t(b[1]) | uint32_t(b[2]) << 8 | uint32_t(b[3]) << 16 | uint32_t(b[4]) << 24;
    for (int k = 5; k < 13; ++k)
        if (b[size_t(k)] != 0xFF) return ""; // the lzma program writes no size
    static const uint32_t preset_dict[10] = {1u << 18, 1u << 20, 1u << 21, 1u << 22, 1u << 22, 1u << 23, 1u << 23, 1u << 24, 1u << 25, 1u << 26};
    for (const int level : {6, 9, 5, 7, 8, 4, 3, 2, 1, 0})
        for (const bool extreme : {false, true})
        {
            if (preset_dict[level] != dict) continue;
            if (lzma_alone_pack(inner, uint32_t(level) | (extreme ? LZMA_PRESET_EXTREME : 0)) == b)
                return "lzma " + std::to_string(level) + (extreme ? "e" : "") + " " + std::to_string(inner.size());
        }
    return "";
}

// An archive's contents' folder (or file): its name without the extension, else with ".contents".
std::string contents_name(const std::string& path, const char* ext)
{
    const std::string e(ext);
    if (!e.empty() && path.size() > e.size() && path.compare(path.size() - e.size(), e.size(), e) == 0) return path.substr(0, path.size() - e.size());
    return path + ".contents";
}

} // namespace

SampleAsWhole::SampleAsWhole(uint64_t whole_bytes) { g_sample_floor = dictionary_for(whole_bytes); }
SampleAsWhole::~SampleAsWhole() { g_sample_floor = 0; }

// v26: a picture's shape for mix-v2, where the rope's search gives none, for a file not text (under
// 95% of its bytes printable ASCII or white space). With the mean difference at a lag (over 2,048
// evenly spread bytes): the step of 1 to 4 bytes with the least (the bytes a pixel), then the line,
// a multiple of the step of 8 to 16,384 pixels and no more than half the file, with the least.
// Nothing for text, or a file too short for two lines of 8 pixels. A guess: mixing then weighs it
// against the file as bytes.
// Text, as mixing weighs it: at least 95% of its bytes printable ASCII or white space.
static bool text_like(std::span<const uint8_t> b)
{
    uint64_t text = 0;
    for (const uint8_t c : b) text += (c >= 32 && c < 127) || c == 9 || c == 10 || c == 13;
    return !b.empty() && double(text) >= 0.95 * double(b.size());
}

// v33 (W1): whether a text reads as the web's (HTML, XML or SVG: four tags or more, one at least
// every 256 bytes; CSS or JavaScript: braces with statements in them, one at least every 512 bytes),
// where mixing primed on MDN's examples is weighed. It is kept only where smaller, so this only spares
// priming's time (about 0.1 s a try) on texts it would not help; C and C++ (an #include) are left out.
// Measured 3 November 2026: it lets through 257 of the 258 pages of 2014, all 11 of Edward's and 242
// of MDN's 255 learning-area files, and none of the repository's 25 Markdown files (9 with four tags
// or more, the docs folder 4.6 s slower for nothing when they were let in) or 114 sources in tools/.
static bool web_like(std::span<const uint8_t> b)
{
    size_t tags = 0, braces = 0, statements = 0;
    for (size_t i = 0; i < b.size(); ++i)
    {
        const uint8_t c = b[i];
        if (c == '<' && i + 1 < b.size() && (std::isalpha(b[i + 1]) || b[i + 1] == '/' || b[i + 1] == '!')) ++tags;
        braces += c == '{';
        statements += c == ';';
    }
    static constexpr std::string_view include = "#include";
    if (std::search(b.begin(), b.end(), include.begin(), include.end()) != b.end()) return false;
    return (tags >= 4 && tags * 256 >= b.size()) || (braces >= 2 && statements >= braces && braces * 512 >= b.size());
}

static std::optional<std::pair<uint32_t, uint32_t>> picture_shape(std::span<const uint8_t> b)
{
    if (b.size() < 64 || text_like(b)) return std::nullopt;
    auto mean_diff = [&](uint64_t lag) {
        const uint64_t span = b.size() - lag, samples = std::min<uint64_t>(span, 2048);
        uint64_t sum = 0;
        for (uint64_t k = 0; k < samples; ++k)
        {
            const uint64_t i = lag + k * span / samples;
            sum += uint64_t(std::abs(int(b[i]) - int(b[i - lag])));
        }
        return double(sum) / double(samples);
    };
    uint32_t step = 1;
    double best = -1;
    for (uint32_t st = 1; st <= 4; ++st)
        if (const double d = mean_diff(st); best < 0 || d < best) best = d, step = st;
    best = -1;
    uint64_t line = 0;
    for (uint64_t l = uint64_t(step) * 8; l <= std::min<uint64_t>(b.size() / 2, uint64_t(step) * 16384); l += step)
        if (const double d = mean_diff(l); best < 0 || d < best) best = d, line = l;
    if (!line) return std::nullopt;
    return std::pair<uint32_t, uint32_t>{uint32_t(line / step), step};
}

// A PNG's pixels' shape, from its recipe: its width and bytes a pixel, where they and the size agree
// with the bytes carried; else nothing. Pixels as stb makes them again ("stb <level> <filter> <w>
// <h> <c> <size>"), or a PNG's rows unfiltered ("skr <skeleton> <row bytes> <pixel bytes> <rows>
// <inner size>", the rows first, then their filter bytes and the skeleton). (v34) A GIF's
// indices ("gif <sub-block size> <skeleton size> <inner size>", the indices first), one byte a
// pixel, where every frame is as wide as the first.
// v34 (8 November 2026): a picture of plain pixels' shape from its own header, for mixing to
// weigh (mix-v4's I, which every reader since v26 reads; the packer's choice alone): its width and its
// bytes a pixel, where its rows follow one another with nothing between. A BMP (BI_RGB or bitfields;
// 8, 24 or 32 bits; rows padded to four bytes, so only where they need none), an uncompressed TGA
// (colour-mapped, true-colour or grey; its size exactly its header's, its ID, its colour map and its
// pixels, with or without the TGA 2 footer), a binary PNM (P5, P6; 8 or 16 bits) and an uncompressed
// TIFF (one plane, its strips one after another), and an uncompressed DDS. Measured: a 800 by 450 photograph as a BMP, whose
// shape guessed from its bytes was 1,618 wide, mixed in 205,787 bytes; as a TGA, PPM or PNG, 800 wide,
// about 193,400 (results/plain-pictures-2026-11-08.md).
static std::optional<std::pair<uint32_t, uint32_t>> header_shape(const std::vector<uint8_t>& b)
{
    const size_t n = b.size();
    auto le16 = [&](size_t at) { return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8; };
    auto le32 = [&](size_t at) { return le16(at) | le16(at + 2) << 16; };
    auto ok = [](uint64_t w, uint64_t c) { return w >= 2 && w <= (1u << 24) && c >= 1 && c <= 4; };
    // BMP
    if (n >= 54 && b[0] == 'B' && b[1] == 'M' && le32(14) >= 40)
    {
        const int32_t w = int32_t(le32(18)), h = int32_t(le32(22));
        const uint32_t bpp = le16(28), compression = le32(30);
        if (w > 0 && h != 0 && (bpp == 8 || bpp == 24 || bpp == 32) && (compression == 0 || compression == 3))
        {
            const uint64_t stride = (uint64_t(w) * bpp + 31) / 32 * 4;
            if (stride == uint64_t(w) * bpp / 8 && le32(10) + stride * uint64_t(h < 0 ? -int64_t(h) : h) <= n && ok(uint64_t(w), bpp / 8))
                return std::pair<uint32_t, uint32_t>{uint32_t(w), bpp / 8};
        }
        return std::nullopt;
    }
    // Binary PNM: "P5" or "P6", then width, height and the largest value, as decimal numbers between
    // white space, and one white-space byte before the pixels.
    if (n >= 8 && b[0] == 'P' && (b[1] == '5' || b[1] == '6'))
    {
        size_t at = 2;
        uint64_t v[3] = {0, 0, 0};
        for (int k = 0; k < 3; ++k)
        {
            while (at < n && (b[at] == ' ' || b[at] == '\t' || b[at] == '\n' || b[at] == '\r')) ++at;
            if (at >= n || b[at] < '0' || b[at] > '9') return std::nullopt;
            while (at < n && b[at] >= '0' && b[at] <= '9' && v[k] < (1u << 24)) v[k] = v[k] * 10 + (b[at++] - '0');
        }
        if (at >= n) return std::nullopt;
        const uint64_t per = (b[1] == '6' ? 3 : 1) * (v[2] > 255 ? 2 : 1);
        if (v[2] < 1 || v[2] > 65535 || at + 1 + v[0] * v[1] * per != n || !ok(v[0], per)) return std::nullopt;
        return std::pair<uint32_t, uint32_t>{uint32_t(v[0]), uint32_t(per)};
    }
    // TIFF, little- or big-endian: its first IFD's width, bits a sample, samples a pixel, compression
    // 1 (none), one plane, and its strips one after another to the end of the pixels.
    if (n >= 8 && ((b[0] == 'I' && b[1] == 'I' && b[2] == 42 && b[3] == 0) || (b[0] == 'M' && b[1] == 'M' && b[2] == 0 && b[3] == 42)))
    {
        const bool big = b[0] == 'M';
        auto u16 = [&](size_t at) { return big ? uint32_t(b[at]) << 8 | b[at + 1] : le16(at); };
        auto u32 = [&](size_t at) { return big ? u16(at) << 16 | u16(at + 2) : le32(at); };
        const uint64_t ifd = u32(4);
        if (ifd + 2 > n) return std::nullopt;
        const uint32_t count = u16(size_t(ifd));
        if (ifd + 2 + uint64_t(count) * 12 > n) return std::nullopt;
        uint64_t width = 0, height = 0, bits = 8, spp = 1, compression = 1, planar = 1, strips = 0, offset = 0;
        for (uint32_t k = 0; k < count; ++k)
        {
            const size_t e = size_t(ifd + 2 + uint64_t(k) * 12);
            const uint32_t tag = u16(e), type = u16(e + 2), cnt = u32(e + 4);
            const uint64_t value = type == 3 ? u16(e + 8) : u32(e + 8);
            if (tag == 256) width = value;
            else if (tag == 257) height = value;
            else if (tag == 258) bits = cnt <= (type == 3 ? 2u : 1u) ? value : (u32(e + 8) + 2 <= n ? u16(u32(e + 8)) : 0);
            else if (tag == 259) compression = value;
            else if (tag == 277) spp = value;
            else if (tag == 284) planar = value;
            else if (tag == 273) strips = cnt, offset = value;
        }
        if (compression != 1 || planar != 1 || (bits != 8 && bits != 16) || strips == 0 || !ok(width, spp * bits / 8)) return std::nullopt;
        if (strips == 1 && offset + width * height * spp * bits / 8 > n) return std::nullopt;
        return std::pair<uint32_t, uint32_t>{uint32_t(width), uint32_t(spp * bits / 8)};
    }
    // DDS (8 November 2026), uncompressed: "DDS ", a header of 124 bytes, its pixel format RGB (flag
    // 0x40) or luminance (0x20000), not a FourCC's, of 8, 16, 24 or 32 bits; its rows (a pitch, where it
    // gives one, of exactly the width's bytes) from byte 128, the largest image first.
    if (n >= 128 && std::memcmp(b.data(), "DDS ", 4) == 0 && le32(4) == 124 && le32(76) == 32)
    {
        const uint32_t flags = le32(8), h = le32(12), w = le32(16), pitch = le32(20), pf = le32(80), bits = le32(88);
        if ((pf & 0x4) || !(pf & (0x40 | 0x20000)) || (bits != 8 && bits != 16 && bits != 24 && bits != 32) || h == 0) return std::nullopt;
        if ((flags & 0x8) && pitch != uint64_t(w) * (bits / 8)) return std::nullopt;
        if (128 + uint64_t(w) * h * (bits / 8) > n || !ok(w, bits / 8)) return std::nullopt;
        return std::pair<uint32_t, uint32_t>{w, bits / 8};
    }
    // TGA: no mark of its own, so its size must be exactly what its header says.
    if (n >= 18 && (b[1] == 0 || b[1] == 1) && (b[2] == 1 || b[2] == 2 || b[2] == 3))
    {
        const uint64_t id = b[0], maplen = le16(5), mapbits = b[7], w = le16(12), h = le16(14), bpp = b[16];
        const uint64_t map = b[1] ? (maplen * mapbits + 7) / 8 : 0;
        if ((bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) || w < 2 || h < 1) return std::nullopt;
        const uint64_t need = 18 + id + map + w * h * (bpp / 8);
        const bool footer = n >= 26 && need + 26 <= n && std::memcmp(b.data() + n - 18, "TRUEVISION-XFILE.\0", 18) == 0;
        if (n != need && !footer) return std::nullopt;
        if (!ok(w, bpp / 8)) return std::nullopt;
        return std::pair<uint32_t, uint32_t>{uint32_t(w), uint32_t(bpp / 8)};
    }
    return std::nullopt;
}

static std::optional<std::pair<uint32_t, uint32_t>> recipe_shape(const std::string& recipe, const std::vector<uint8_t>& bytes)
{
    const size_t size = bytes.size();
    int level = 0, filter = 0;
    unsigned long long w = 0, h = 0, c = 0, n = 0, skeleton = 0;
    char extra = 0;
    if (recipe.rfind("stb ", 0) == 0 && std::sscanf(recipe.c_str(), "stb %d %d %llu %llu %llu %llu%c", &level, &filter, &w, &h, &c, &n, &extra) == 6)
    {
        if (w < 2 || h < 2 || c < 1 || c > 4 || w > (1u << 24) || n != size || w * h * c != n) return std::nullopt;
        return std::pair<uint32_t, uint32_t>{uint32_t(w), uint32_t(c)};
    }
    unsigned long long row = 0;
    if (recipe.rfind("skr ", 0) == 0 && std::sscanf(recipe.c_str(), "skr %llu %llu %llu %llu %llu%c", &skeleton, &row, &c, &h, &n, &extra) == 5)
    {
        if (c < 1 || c > 8 || row % c != 0 || row / c < 2 || row / c > (1u << 24) || h < 2 || n != size || skeleton > n ||
            h > (n - skeleton) / (row + 1) || (row + 1) * h + skeleton != n)
            return std::nullopt;
        return std::pair<uint32_t, uint32_t>{uint32_t(row / c), uint32_t(c)};
    }
    unsigned long long block = 0;
    if (recipe.rfind("pcx ", 0) == 0 && std::sscanf(recipe.c_str(), "pcx %llu %llu%c", &skeleton, &n, &extra) == 2 && n == size && skeleton <= n)
        return pcx_shape(bytes, size_t(skeleton)); // (v34: its pixels, planes interleaved)
    if (recipe.rfind("gif ", 0) == 0 && std::sscanf(recipe.c_str(), "gif %llu %llu %llu%c", &block, &skeleton, &n, &extra) == 3 && n == size)
        if (const auto w = gif_width(bytes, size_t(skeleton)); w && *w <= (1u << 24)) return std::pair<uint32_t, uint32_t>{*w, 1};
    return std::nullopt;
}

static void ways_but_lzma2(FileWays& w, const std::vector<uint8_t>& bytes, double rope_seconds, uint32_t rope_newest, bool pieces);
static FileWays file_ways_uncached(const std::vector<uint8_t>& bytes, double rope_seconds, uint32_t rope_newest, bool pieces);

struct PatternRuns
{
    uint64_t segments = 0;
    std::vector<uint8_t> code;
};
std::optional<PatternRuns> pattern_runs(const std::vector<uint8_t>& b); // (below)

namespace {
// The ways found for a file, kept for the run by its SHA-256 and the settings that made them: the
// File Locator packs a file, then weighs it, and the weighing asks for the same ways of the same
// bytes (on enwik9, 734 s of LZMA2's estimate and the rope's code again). The rope's search was
// kept already (rope_search); everything else in them follows from it and the bytes, so what is
// kept is what would be made again. Kept without their codes (KeptWays, below), at most 4,096 files'
// and 64 MiB, the oldest let go first; a result a force stop cut short is never kept.
// Kept without their codes (the rope's, the pieces' and the runs'): they follow exactly from the
// bytes and what is kept (the waves, the pieces' cuts), and are made again when asked for, in an
// encoding's time, not a search's. Keeping them held up to 2 GiB, as much as the files again (the
// memory pass of 7 November 2026). Their sizes are kept, to check what is made again against.
struct KeptWays
{
    FileWays w; // with rope_code, pieces_z, pieces_code and runs_code empty
    size_t rope_code = 0, pieces_z = 0, pieces_code = 0, runs_code = 0;
};
uint64_t held(const KeptWays& k) { return k.w.pieces_way.size() + k.w.pieces_list.size() * 16 + 512; }

KeptWays kept_of(const FileWays& w)
{
    KeptWays k{w, w.rope_code.size(), w.pieces_z.size(), w.pieces_code.size(), w.runs_code.size()};
    // (LZMA2's figure still to come is waited for here, not kept as its future: the task reads the
    // caller's bytes, and a copy of its future in the cache would let the caller free them while it
    // still read: review of 9 November 2026)
    if (k.w.lzma2_later.valid())
    {
        k.w.lzma2 = k.w.lzma2_later.get();
        k.w.lzma2_later = {};
    }
    k.w.rope_code = {};
    k.w.pieces_z = {};
    k.w.pieces_code = {};
    k.w.runs_code = {};
    return k;
}

struct WaysCache
{
    std::mutex mx;
    std::deque<std::pair<std::string, std::shared_ptr<const KeptWays>>> kept;
    uint64_t bytes = 0;
};
WaysCache& ways_cache()
{
    static WaysCache c;
    return c;
}

// What mixing came to, by the file's SHA-256 (mixed_as_found).
std::mutex g_mixed_mx;
std::map<std::string, MixedAs> g_mixed;
void note_mixed(const std::string& sha, const std::string& way, uint64_t bytes)
{
    std::lock_guard<std::mutex> lock(g_mixed_mx);
    g_mixed[sha] = {way, bytes};
}
} // namespace

std::optional<MixedAs> mixed_as_found(const std::vector<uint8_t>& bytes)
{
    {
        std::lock_guard<std::mutex> lock(g_mixed_mx);
        if (g_mixed.empty()) return std::nullopt; // (nothing mixed: no SHA-256 worked out for nothing)
    }
    const std::string sha = sha256_hex(bytes);
    std::lock_guard<std::mutex> lock(g_mixed_mx);
    if (auto it = g_mixed.find(sha); it != g_mixed.end()) return it->second;
    return std::nullopt;
}

FileWays file_ways(const std::vector<uint8_t>& bytes, double rope_seconds, uint32_t rope_newest, bool pieces)
{
    char t[64];
    std::snprintf(t, sizeof t, "|%.6f|%u|%d|%d|%d", rope_seconds, rope_newest, int(pieces), int(rope_search_every_wave()), int(optimise_search()));
    Sha256 h;
    h.update(std::span<const uint8_t>(bytes.data(), bytes.size()));
    const std::string key = Sha256::hex(h.finish()) + t;
    WaysCache& c = ways_cache();
    std::shared_ptr<const KeptWays> hit;
    {
        std::lock_guard<std::mutex> lock(c.mx);
        for (const auto& [k, kw] : c.kept)
            if (k == key) hit = kw;
    }
    if (hit)
    {
        // Its codes made again from the bytes and the waves and cuts kept; each must come out its
        // kept size, or the ways are found afresh.
        FileWays w = hit->w;
        if (hit->rope_code) w.rope_code = rope_code(bytes, w.rope);
        if (hit->runs_code)
            if (auto pr = pattern_runs(bytes)) w.runs_code = std::move(pr->code);
        if (hit->pieces_z || hit->pieces_code)
        {
            Pieces p;
            p.list = w.pieces_list;
            pieces_halves(bytes, p);
            w.pieces_z = std::move(p.z);
            w.pieces_code = rope_code(p.r, w.pieces_rope);
        }
        if (w.rope_code.size() == hit->rope_code && w.runs_code.size() == hit->runs_code && w.pieces_z.size() == hit->pieces_z &&
            w.pieces_code.size() == hit->pieces_code)
        {
            progress("its ways as found a moment ago (the same bytes, the same settings)");
            return w;
        }
    }
    FileWays w = file_ways_uncached(bytes, rope_seconds, rope_newest, pieces);
    if (w.forced || force_requested()) return w;
    auto kept = std::make_shared<const KeptWays>(kept_of(w));
    const uint64_t need = held(*kept);
    std::lock_guard<std::mutex> lock(c.mx);
    while (!c.kept.empty() && (c.kept.size() >= 4096 || c.bytes + need > (uint64_t(64) << 20)))
    {
        c.bytes -= held(*c.kept.front().second);
        c.kept.pop_front();
    }
    c.kept.emplace_back(key, std::move(kept));
    c.bytes += need;
    return w;
}

void forget_file_ways()
{
    {
        WaysCache& c = ways_cache();
        std::lock_guard<std::mutex> lock(c.mx);
        c.kept.clear();
        c.bytes = 0;
    }
    std::lock_guard<std::mutex> lock(g_mixed_mx);
    g_mixed.clear();
}

// Repeating bytes or patterns (Edward, 2 November 2026: "That should be tracked and squashed down
// to length x 00 using a repeating character counter"; "the check likely needs to come before
// anything else ... Should track a big uint count and the repeating byte or pattern"). The file cut
// into segments, each a pattern of 1 to 64 bytes and how many times it repeats (the smallest
// pattern whose repeats from there reach 4 KiB, followed as far as they go), with what lies between
// carried as it is (a segment of one, the bytes their own pattern); given only where the segments
// average 4 KiB or more and what lies between is at most a sixty-fourth of the file, and the file is
// 64 KiB or more. (Each place is tried against the 64 patterns at most once, and a file that is not
// so is given up on after a sixty-fourth of it: about one look a byte at most.) The code, as the v33
// draft's "runs" carries it: each segment its count (a varint, as long as it needs: a count of any
// size), its pattern's length (a varint) and its pattern's bytes. LZMA2 repeats at most 273 bytes at
// a time (300 MB of zeros: 43,713 bytes), the rope's wave of differences codes one value in a few
// bytes but two at about a bit a byte, and the runs a segment in a few bytes.
// Ramps too (2 November 2026, Edward: "scales of repeating bytes", as not-a-pattern-v1 sets aside
// for the lines, FILTER-PLUGINS §17): values of 1, 2, 4 or 8 bytes, little- or big-endian, each the
// one before plus a fixed step other than 0, wrapping (a counter, an index of offsets, a gradient),
// tried where no pattern holds, to the same 4 KiB. Its segment: the count of values, a pattern
// length of 0 to say it is a ramp, a byte for the values' width and order (0 to 3 for 1, 2, 4 or 8
// bytes, plus 4 for big-endian), then the first value and the step, each of that width,
// little-endian.

std::optional<PatternRuns> pattern_runs(const std::vector<uint8_t>& b)
{
    const size_t n = b.size();
    if (n < (size_t(64) << 10)) return std::nullopt;
    constexpr size_t kMaxPattern = 64, kLong = 4096;
    const uint64_t most_segments = n / kLong, most_between = n / 64;
    PatternRuns out;
    auto put = [&](uint64_t v) {
        while (v >= 0x80)
        {
            out.code.push_back(uint8_t(v | 0x80));
            v >>= 7;
        }
        out.code.push_back(uint8_t(v));
    };
    uint64_t between = 0;
    size_t from = n; // (where bytes between patterns began; n: none)
    auto flush = [&](size_t to) {
        if (from >= to) return;
        put(1);
        put(to - from);
        out.code.insert(out.code.end(), b.begin() + std::ptrdiff_t(from), b.begin() + std::ptrdiff_t(to));
        ++out.segments;
        from = n;
    };
    for (size_t i = 0; i < n;)
    {
        size_t pattern = 0;
        for (size_t p = 1; p <= kMaxPattern && i + kLong <= n; ++p)
        {
            size_t j = i + p;
            while (j < i + kLong && b[j] == b[j - p]) ++j;
            if (j == i + kLong)
            {
                pattern = p;
                break;
            }
        }
        if (!pattern)
        {
            // A ramp: the first width and order whose values from here step evenly for 4 KiB.
            int width_code = -1;
            bool big = false;
            uint64_t first = 0, step = 0;
            for (int wc = 0; wc < 4 && width_code < 0 && i + kLong <= n; ++wc)
                for (const bool be : {false, true})
                {
                    if (wc == 0 && be) continue;
                    const size_t w = size_t(1) << wc;
                    const uint64_t mask = w == 8 ? ~uint64_t(0) : (uint64_t(1) << (8 * w)) - 1;
                    auto value = [&](size_t at) {
                        uint64_t v = 0;
                        for (size_t k = 0; k < w; ++k) v |= uint64_t(b[at + k]) << (8 * (be ? w - 1 - k : k));
                        return v;
                    };
                    const uint64_t a = value(i), d = (value(i + w) - a) & mask;
                    if (d == 0) continue;
                    // (each value the one before plus d, as far as 4 KiB of whole values)
                    uint64_t expect = a;
                    size_t at = i;
                    while (at + w <= i + kLong && value(at) == expect)
                    {
                        at += w;
                        expect = (expect + d) & mask;
                    }
                    if (at + w > i + kLong)
                    {
                        width_code = wc, big = be, first = a, step = d;
                        break;
                    }
                }
            if (width_code < 0)
            {
                if (from == n) from = i;
                ++i;
                if (++between > most_between) return std::nullopt;
                continue;
            }
            flush(i);
            const size_t w = size_t(1) << width_code;
            const uint64_t mask = w == 8 ? ~uint64_t(0) : (uint64_t(1) << (8 * w)) - 1;
            uint64_t expect = first, count = 0;
            size_t at = i;
            while (at + w <= n)
            {
                uint64_t v = 0;
                for (size_t k = 0; k < w; ++k) v |= uint64_t(b[at + k]) << (8 * (big ? w - 1 - k : k));
                if (v != expect) break;
                ++count;
                at += w;
                expect = (expect + step) & mask;
            }
            put(count);
            put(0);
            out.code.push_back(uint8_t(width_code | (big ? 4 : 0)));
            for (size_t k = 0; k < w; ++k) out.code.push_back(uint8_t(first >> (8 * k)));
            for (size_t k = 0; k < w; ++k) out.code.push_back(uint8_t(step >> (8 * k)));
            if (++out.segments > most_segments) return std::nullopt;
            i = at;
            continue;
        }
        flush(i);
        size_t j = i + kLong;
        while (j < n && b[j] == b[j - pattern]) ++j;
        const uint64_t count = (j - i) / pattern;
        put(count);
        put(pattern);
        out.code.insert(out.code.end(), b.begin() + std::ptrdiff_t(i), b.begin() + std::ptrdiff_t(i + pattern));
        if (++out.segments > most_segments) return std::nullopt;
        i += size_t(count * pattern);
    }
    flush(n);
    if (out.segments > most_segments) return std::nullopt;
    return out;
}

// Whether a file holds long stretches it repeats, however far apart: points chosen by the bytes
// themselves (a rolling hash over 64 bytes, about one point each 4 KiB, wherever the bytes fall),
// the 64 bytes after each hashed, and a repeat counted where a hash is met again. One pass, about
// 50 ms over 52 MB. Samples cannot see such repeats, though a whole LZMA2 pass can: 20 MB of random
// bytes three times over, 60 MB, came out at 60,001,033 bytes from a figure made from samples, where
// LZMA2 made it 20,006,996 (7 November 2026). Where 1% of the points or more repeat, it says so.
static bool long_repeats(std::span<const uint8_t> b)
{
    if (b.size() < 4096) return false;
    std::array<uint64_t, 256> gear{};
    uint64_t z = 0x5EED5EEDull;
    for (uint64_t& g : gear)
    {
        z += 0x9E3779B97F4A7C15ull;
        uint64_t x = z;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        g = x ^ (x >> 31);
    }
    std::unordered_set<uint64_t> seen;
    seen.reserve(b.size() / 4096 + 16);
    uint64_t h = 0, points = 0, again = 0;
    const size_t end = b.size() - 64;
    for (size_t i = 0; i < end; ++i)
    {
        h = (h << 1) + gear[b[i]]; // (its last 64 bytes, the older shifted out)
        if ((h >> 52) != 0) continue; // (one in 4096)
        uint64_t k = 1469598103934665603ull;
        for (size_t j = i + 1; j <= i + 64; ++j) k = (k ^ b[j]) * 1099511628211ull;
        ++points;
        if (!seen.insert(k).second) ++again;
    }
    return points && again * 100 >= points;
}

// A large file LZMA2 cannot shrink (sound, film, anything compressed already), told from three
// samples of 1 MiB (its start, middle and end; LZMA2's estimate of each, preset 6): each sample's
// figure where every one saves under 2% and the file repeats nothing far apart (long_repeats);
// nothing otherwise. (The FLAC of 52 MB: 0.78%, 0.12% and 1.64%, its fade at the end.)
static std::optional<std::array<uint64_t, 3>> flat_samples(const std::vector<uint8_t>& bytes)
{
    constexpr size_t kSample = size_t(1) << 20;
    if (bytes.size() < (size_t(16) << 20)) return std::nullopt;
    const size_t n = bytes.size();
    const size_t at[3] = {0, n / 2 - kSample / 2, n - kSample};
    std::array<uint64_t, 3> got{};
    for (int k = 0; k < 3; ++k)
    {
        const std::vector<uint8_t> sample(bytes.begin() + std::ptrdiff_t(at[k]), bytes.begin() + std::ptrdiff_t(at[k] + kSample));
        const uint64_t e = estimate(sample); // (kept by its bytes: asked again, not made again)
        if (!e || e * 100 < uint64_t(kSample) * 98) return std::nullopt;
        got[size_t(k)] = e;
    }
    if (long_repeats(bytes)) return std::nullopt;
    return got;
}

// A file's LZMA2 figure for weighing its ways: LZMA2's estimate (preset 6), or where the run keeps a
// first pass (g_keep_first, one file carried as it is), the stream's own first pass, kept.
static uint64_t whole_estimate(const std::vector<uint8_t>& bytes)
{
    // A large file LZMA2 cannot shrink (flat_samples): its figure from its samples, not a whole pass.
    // LZMA2 is at its slowest on such data (a FLAC of 52 MB: 29.1 s of its 34 s to pack were this
    // pass, where LZMA2 took 0.1% off; 6 November 2026), and a figure that close to the file's size
    // only stands beside ways that beat it by far. The sample that shrank least stands for the whole:
    // the average had the FLAC's figure 0.8% under its pass, so LZMA2 was taken over the rope and
    // came out larger.
    if (const auto flat = flat_samples(bytes))
        return uint64_t(double(bytes.size()) * double(*std::max_element(flat->begin(), flat->end())) / double(size_t(1) << 20));
    if (!g_keep_first.load(std::memory_order_relaxed) || bytes.empty()) return estimate(bytes);
    const uint32_t dict = std::max(dictionary_for(bytes.size()), g_sample_floor.load(std::memory_order_relaxed));
    constexpr uint32_t preset = 9 | LZMA_PRESET_EXTREME;
    std::vector<uint8_t> code = [&] {
        const timings::Scope t("pack.lzma2.first-pass-kept");
        return encode_lzma2(bytes, dict, false, preset, -1, 0, true);
    }();
    const uint64_t n = code.size(); // (0: abandoned by a force stop, as estimate gives)
    if (n)
    {
        std::string key = first_pass_key(bytes, dict, false, preset);
        std::lock_guard<std::mutex> lock(g_first_mx);
        g_first_key = std::move(key);
        g_first_code = std::move(code);
    }
    return n;
}

uint64_t lzma2_of(FileWays& w)
{
    if (w.lzma2_later.valid())
    {
        w.lzma2 = w.lzma2_later.get();
        w.lzma2_later = {};
    }
    return w.lzma2;
}

// LZMA2's figure for a file the rope was not searched for, made on a thread of its own and taken
// when it is first read (lzma2_of): nothing reads it before mixing is weighed, so the two run at
// once. (6 November 2026, IDEAS 19.120 (a): a single file's first pass, 9e, had run alone before
// its mixing; dickens 49.4 s to 36.5 s in the prototype. The same figure, so the same bytes.)
static std::shared_future<uint64_t> whole_estimate_later(const std::vector<uint8_t>& bytes)
{
    const std::atomic<int>* stop = current_stop();
    const std::vector<uint8_t>* b = &bytes;
    return std::async(std::launch::async, [stop, b] {
               const StopScope scope(stop, nullptr);
               return whole_estimate(*b);
           }).share();
}

static FileWays file_ways_uncached(const std::vector<uint8_t>& bytes, double rope_seconds, uint32_t rope_newest, bool pieces)
{
    FileWays w;
    if (auto pr = pattern_runs(bytes))
    {
        progress("a file of " + std::to_string(pr->segments) + " segment(s) of a repeating byte or pattern, averaging " +
                 std::to_string(bytes.size() / pr->segments) + " bytes: LZMA2, the rope's wave of differences and the segments, not searched");
        w.runs = pr->segments;
        w.lzma2 = whole_estimate(bytes);
        w.rope = RopeParams::parse("L8 W1 S1 P1 K0");
        w.rope_code = rope_code(bytes, w.rope);
        uint64_t n = w.rope_code.size(), vl = 1;
        while (n >>= 7) ++vl;
        w.rope_bytes = w.rope_code.size() + vl;
        w.tried = 1;
        w.runs_code = std::move(pr->code);
        w.pieces_said = "a repeating byte or pattern: not cut";
        if (force_requested()) w.forced = true;
        return w;
    }
    // A text the rope cannot win (the review of the weighing's order, 2 November 2026: on Edward's
    // enwik9, made for decoding, the rope's search took 3,123 of 4,759 s and LZMA2 carried it). On
    // text the rope's best is its line wave (C2 G1 A1, IDEAS 19.99: "always the line wave"), so that wave
    // alone on the file's first 256 KiB, against LZMA2's estimate of the same, says how the search
    // would end: where the rope wins (a table of digits, a CSV, a word list) it came to 0.84 to 0.98
    // of LZMA2 there and 0.84 to 0.92 after the whole search; where it loses (prose, code, the
    // manual) 1.74 to 2.54 there and 1.77 to 2.57 after. At 1.25 or more, neither the rope's search
    // nor the pieces (LZMA2 and the rope by turns) are tried: LZMA2 alone is weighed, and mixing
    // after it as before. Not where Try every way is asked for itself (Edward: "make sure that
    // people can search longer if they choose to"; METHODS: with it the rope's shortcuts are off),
    // only where Optimise Search turns it on for a file, for mixing's sake (over 16 MiB).
    const bool asked_every = rope_search_every_wave() && !optimise_search();
    if (rope_newest >= 5 && !asked_every && bytes.size() >= (size_t(64) << 10))
    {
        const std::span<const uint8_t> start(bytes.data(), std::min<size_t>(bytes.size(), size_t(256) << 10));
        if (text_like(start))
        {
            size_t longest = 0, line = 0;
            for (const uint8_t c : start)
            {
                ++line;
                if (c == '\n') longest = std::max(longest, line), line = 0;
            }
            longest = std::max(longest, line);
            const RopeParams wave = RopeParams::parse("L8 W" + std::to_string(std::clamp<size_t>(longest, 2, 4096)) + " S1 P0 K0 C2 G1 A1");
            const uint64_t by_rope = rope_code(start, wave).size();
            const uint64_t by_lzma2 = estimate(std::vector<uint8_t>(start.begin(), start.end()));
            if (by_rope * 4 >= by_lzma2 * 5)
            {
                char ratio[32];
                std::snprintf(ratio, sizeof ratio, "%.2f", double(by_rope) / double(std::max<uint64_t>(by_lzma2, 1)));
                w.rope_said = std::string("not searched: a text whose start its line wave makes ") + ratio + " times LZMA2's";
                progress(w.rope_said);
                w.lzma2_later = whole_estimate_later(bytes);
                w.rope_bytes = UINT64_MAX;
                w.pieces_said = "not cut: the rope does not win this text";
                if (force_requested()) w.forced = true;
                return w;
            }
        }
    }
    // Any other file (not a text) over 512 KiB the rope cannot win (2 November 2026, on Edward's two maps of 160
    // MB: 768 s of search, and LZMA2 carried the file). The rope's own search on the file's first
    // 256 KiB, against LZMA2's estimate of the same, says how the whole search would end: on 22
    // files (pictures as raw pixels, a sound, programs, a map, mozilla's tar, random bytes) where the
    // rope won whole (0.73 to 0.94 of LZMA2) it came to 0.69 to 0.94 there, and where it lost (1.15
    // to 5.71 whole) 1.23 to 3.71 there, in 0.2 to 7 s against 6 to 168 s for the whole
    // (results/rope-probe-2026-11-02.md). At 1.1 or more, neither the rope's search nor the pieces
    // are tried, as for a text above.
    // Where the start says no but only just (under 1.2), 256 KiB from the file's middle is asked
    // too, and the search made where the rope wins there (under 1.0) (3 November 2026). Silesia's mr,
    // a scan whose first 256 KiB are its header and first slice, came to 1.09 at its start (by `sieve
    // rope` against xz's preset 9e) and 0.92 in its middle, and the rope carried it whole at 0.85
    // (2,314,195 bytes against LZMA2's 2,735,555). Asking the middle wherever the start said no cost
    // Silesia 238 s for nothing more: samba (1.46, then 0.84) and sao (1.11, then 1.07) were searched
    // and LZMA2 carried them still. Every file the rope lost on in the measurement above came to 1.23
    // or more at its start.
    if (rope_newest >= 5 && !asked_every && bytes.size() > (size_t(512) << 10) && !text_like(std::span<const uint8_t>(bytes.data(), size_t(256) << 10)))
    {
        size_t tried = 0;
        auto ratio_at = [&](size_t from) {
            const std::span<const uint8_t> part(bytes.data() + from, size_t(256) << 10);
            const RopeSearch probe = [&] {
                const timings::Scope t("pack.rope.probe");
                return rope_search(part, rope_seconds, rope_newest);
            }();
            tried += probe.tried;
            const uint64_t by_rope = rope_code(part, probe.best).size();
            const uint64_t by_lzma2 = estimate(std::vector<uint8_t>(part.begin(), part.end()));
            return double(by_rope) / double(std::max<uint64_t>(by_lzma2, 1));
        };
        const double at_start = ratio_at(0);
        // (The middle asked only where v33 is made: v32 and older make what they made, byte for byte,
        // as NEXT-VERSION promises; 1.0 there stands for "no", as before the middle was asked.)
        const double at_middle = at_start >= 1.1 && at_start < 1.2 ? (rope_newest >= 16 ? ratio_at(bytes.size() / 2) : 1.0) : 0;
        if (at_start >= 1.1 && (at_start >= 1.2 || at_middle >= 1.0) && !force_requested())
        {
            char ratio[96];
            if (at_middle > 0) std::snprintf(ratio, sizeof ratio, "%.2f (and 256 KiB from its middle %.2f)", at_start, at_middle);
            else std::snprintf(ratio, sizeof ratio, "%.2f", at_start);
            w.rope_said = std::string("not searched: its first 256 KiB the rope's search makes ") + ratio + " times LZMA2's";
            progress(w.rope_said);
            w.tried += tried;
            w.lzma2_later = whole_estimate_later(bytes);
            w.rope_bytes = UINT64_MAX;
            w.pieces_said = "not cut: the rope does not win this file";
            if (force_requested()) w.forced = true;
            return w;
        }
    }
    // LZMA2's estimate of the whole file beside the rope's search and the pieces, on a thread of its
    // own: the same numbers, sooner (32 MB of random bytes: 22.9 s to 21.7; the estimate alone is
    // 17.7 s of it, and LZMA2 gives it no faster without a different number). With one thread, one
    // after the other as before.
    uint64_t lzma2 = 0;
    for_each_index(2, std::min(2u, pack_threads()), [&](size_t task) {
        if (task == 1) lzma2 = whole_estimate(bytes);
        else ways_but_lzma2(w, bytes, rope_seconds, rope_newest, pieces);
    }, true);
    w.lzma2 = lzma2;
    if (force_requested()) w.forced = true;
    return w;
}

static void ways_but_lzma2(FileWays& w, const std::vector<uint8_t>& bytes, double rope_seconds, uint32_t rope_newest, bool pieces)
{
    auto varint_of = [](uint64_t n) {
        uint64_t v = 1;
        while (n >>= 7) ++v;
        return v;
    };
    const RopeSearch found = [&] {
        const timings::Scope t("pack.rope.search");
        return rope_search(bytes, rope_seconds, rope_newest);
    }();
    w.tried += found.tried;
    w.rope = found.best;
    if (force_requested()) // abandoned: no way but LZMA2's (the caller leaves the file as it is)
    {
        w.forced = true;
        return;
    }
    {
        const timings::Scope t("pack.rope.code");
        w.rope_code = rope_code(bytes, found.best);
    }
    w.rope_bytes = w.rope_code.size() + varint_of(w.rope_code.size());
    if (!pieces) w.pieces_said = "not tried";
    else if (stop_requested()) w.pieces_said = "stopped";
    if (pieces && !stop_requested())
    {
        Pieces p = [&] {
            const timings::Scope t("pack.pieces.cut");
            return pieces_of(bytes);
        }();
        if (force_requested()) // its costs may be from passes abandoned part way: not used
        {
            w.forced = true;
            return;
        }
        if (!p.list.empty())
        {
            const timings::Scope t("pack.pieces.rope");
            const RopeSearch pr = rope_search(p.r, rope_seconds, rope_newest);
            w.tried += pr.tried;
            w.has_pieces = true;
            w.pieces_rope = pr.best;
            w.pieces_code = rope_code(p.r, pr.best);
            w.pieces_way = "pieces " + pieces_text(p.list) + " rope " + pr.best.text();
            w.pieces_bytes = estimate(p.z) + w.pieces_code.size() + varint_of(w.pieces_code.size()) + w.pieces_way.size();
            w.pieces_z = std::move(p.z);
            w.pieces_list = std::move(p.list);
        }
        else w.pieces_said = p.why;
    }
}

namespace {

// A text's lines, as locate.cpp's unpacking splits them (at each line feed).
std::vector<std::string_view> lines_of(const std::vector<uint8_t>& t)
{
    std::vector<std::string_view> out;
    const char* p = reinterpret_cast<const char*>(t.data());
    size_t at = 0;
    for (size_t i = 0; i < t.size(); ++i)
        if (t[i] == '\n')
        {
            out.emplace_back(p + at, i - at);
            at = i + 1;
        }
    out.emplace_back(p + at, t.size() - at);
    return out;
}

// The mask of `base`'s lines that makes `text` (its lines in base's order), or nothing.
std::optional<std::vector<uint8_t>> mask_of(const std::vector<std::string_view>& text, const std::vector<std::string_view>& base)
{
    if (text.size() > base.size()) return std::nullopt;
    std::vector<uint8_t> mask((base.size() + 7) / 8, 0);
    size_t j = 0;
    for (size_t i = 0; i < base.size() && j < text.size(); ++i)
        if (base[i] == text[j])
        {
            mask[i / 8] |= uint8_t(1u << (i % 8));
            ++j;
        }
    if (j != text.size()) return std::nullopt;
    return mask;
}

bool is_program(const std::vector<uint8_t>& b)
{
    const std::string k = file_kind(b, b.size());
    return k == "EXE" || k == "ELF";
}

} // namespace

namespace {

// The line an item's way ("item K <place>") names.
size_t item_line_of_way(const std::string& way) { return size_t(std::stoull(way.substr(5, way.find(' ', 5) - 5))); }

// A place (hex) as `width` raw bytes, most significant first.
std::vector<uint8_t> place_bytes_of(const std::string& hex, uint32_t width)
{
    std::string h = BigUint::from_hex(hex).to_hex(size_t(width) * 2);
    std::vector<uint8_t> out(width);
    auto digit = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    for (uint32_t i = 0; i < width && 2 * i + 1 < h.size(); ++i) out[i] = uint8_t(digit(h[2 * i]) * 16 + digit(h[2 * i + 1]));
    return out;
}

} // namespace

namespace {
std::atomic<bool> g_compressed_temporary{true}, g_compressed_permanent{true};
} // namespace

void set_compressed_modes(bool temporary, bool permanent)
{
    g_compressed_temporary = temporary;
    g_compressed_permanent = permanent;
}
bool compressed_temporary() { return g_compressed_temporary.load(std::memory_order_relaxed); }
bool compressed_permanent() { return g_compressed_permanent.load(std::memory_order_relaxed); }

namespace {
std::atomic<int> g_sound_mode{int(SoundMode::temporary)};
} // namespace

void set_sound_mode(SoundMode mode) { g_sound_mode = int(mode); }
SoundMode sound_mode() { return SoundMode(g_sound_mode.load(std::memory_order_relaxed)); }
const char* sound_mode_name(SoundMode mode) { return mode == SoundMode::off ? "off" : mode == SoundMode::permanent ? "permanent" : "temporary"; }
std::optional<SoundMode> sound_mode_named(const std::string& name)
{
    if (name == "off") return SoundMode::off;
    if (name == "temporary") return SoundMode::temporary;
    if (name == "permanent") return SoundMode::permanent;
    return std::nullopt;
}

namespace {

// v25's two ways to make a PNG again exactly, each giving what is carried and its recipe, or nothing:
// stb_image_write's own PNG (the hallway's screenshots), its pixels and the level and filter that
// give it back, its default (8, each row's own filter) first; else its skeleton, its IDATs' deflate
// by preflate, where that gives the PNG back.
std::optional<std::pair<std::vector<uint8_t>, std::string>> png_by_stb(const std::vector<uint8_t>& b)
{
    // stb_image_write lays every PNG out alike: the signature, IHDR, then one IDAT whose zlib stream
    // begins 78 5E (its FLEVEL). A PNG laid out otherwise is none of its, so its pixels are not
    // decoded and encoded again ten times to find that out (0.13.78: under Optimise Search a
    // folder's PNGs are all tried, and Images' 67, mostly not stb's, spent about 20 s each so).
    if (b.size() < 43 || std::memcmp(b.data() + 37, "IDAT", 4) != 0 || b[41] != 0x78 || b[42] != 0x5E) return std::nullopt;
    std::vector<uint8_t> px;
    int w = 0, h = 0, c = 0;
    if (!png_pixels(b.data(), b.size(), px, w, h, c)) return std::nullopt;
    for (const int level : {8, 9, 7, 6, 5, 4, 3, 2, 1, 0})
    {
        const std::string again = stb_png(px, w, h, c, level, -1);
        if (again.size() != b.size() || !std::equal(again.begin(), again.end(), reinterpret_cast<const char*>(b.data()))) continue;
        std::string r = "stb " + std::to_string(level) + " -1 " + std::to_string(w) + " " + std::to_string(h) + " " + std::to_string(c) + " " + std::to_string(px.size());
        return std::make_pair(std::move(px), std::move(r));
    }
    return std::nullopt;
}

std::optional<std::pair<std::vector<uint8_t>, std::string>> png_by_skeleton(const std::vector<uint8_t>& b)
{
    auto sk = png_skeleton(b);
    if (!sk) return std::nullopt;
    size_t skeleton = 0;
    std::vector<uint8_t> whole = sk->inner(skeleton);
    if (deflate_skeleton_remake(whole, skeleton) != b) return std::nullopt;
    std::string r = "sk " + std::to_string(skeleton) + " " + std::to_string(whole.size());
    return std::make_pair(std::move(whole), std::move(r));
}

// v32: as png_by_skeleton, its rows carried unfiltered ("skr", png_resave.hpp)
// where they can be; else as png_by_skeleton made it. Checked before it is kept: the rows filtered
// again give exactly what png_by_skeleton carries, which it checked gives the PNG back.
std::optional<std::pair<std::vector<uint8_t>, std::string>> png_by_skeleton_unfiltered(const std::vector<uint8_t>& b)
{
    auto sk = png_by_skeleton(b);
    if (!sk) return std::nullopt;
    unsigned long long skeleton = 0, size = 0;
    if (std::sscanf(sk->second.c_str(), "sk %llu %llu", &skeleton, &size) != 2) return sk;
    auto u = png_unfiltered(sk->first, skeleton, b);
    unsigned long long s1 = 0, s2 = 0, n = 0, bpp = 0, h = 0;
    if (!u || std::sscanf(u->recipe.c_str(), "skr %llu %llu %llu %llu %llu", &s1, &n, &bpp, &h, &s2) != 5 ||
        png_unfiltered_sk_inner(u->inner, skeleton, n, bpp, h) != sk->first)
        return sk;
    return std::make_pair(std::move(u->inner), std::move(u->recipe));
}

} // namespace

namespace {
std::atomic<bool> g_draft{false};
} // namespace

void set_draft(bool on) { g_draft = on && kDraftVersion != 0; }
bool draft_on() { return g_draft.load(std::memory_order_relaxed); }

namespace {
std::atomic<bool> g_optimise_search{false};
} // namespace

void set_optimise_search(bool on) { g_optimise_search = on; }
bool optimise_search() { return g_optimise_search.load(std::memory_order_relaxed); }

std::pair<bool, const char*> optimised_every_way(std::span<const uint8_t> b)
{
    // (Measured, 1 November 2026 and before: Edward's 153 JPEGs, decode/try the same bytes as
    // decode/no on every one, in 1.24 h against 0.08 h, and size/try smaller on 148 by a median of
    // 2.7%; enwik8 and enwik9 for decoding the same either way; Try every way paying for size over
    // mixing's 16 MiB and under its 4 KiB (enwik8, enwik9, control.py), and the same size between
    // (Don Quixote, pi, a 3653 by 5480 picture): Proof/STATISTICS.md.)
    if (prioritise_decoding()) return {false, "decoding speed chosen: Try every way changed nothing measured so"};
    if (b.size() >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return {true, "a JPEG: mixed whole, 2.7% smaller (median of 153)"};
    // (v34: a WAV's samples already coded by FLAC, its skeleton after them. WoWRevived's seven
    // WAVs at Balanced, 8 November 2026: 192 s searched whole; 52 s with this and the WAV weighed on a
    // sample, the same 223,209,005 bytes.)
    if (b.size() >= 4 && b[0] == 'f' && b[1] == 'L' && b[2] == 'a' && b[3] == 'C') return {false, "a WAV's samples already coded by FLAC"};
    if (b.size() > (uint64_t(16) << 20)) return {true, "over 16 MiB: mixed only so"};
    if (b.size() < 4096) return {true, "under 4 KiB: mixed only so"};
    return {false, "between 4 KiB and 16 MiB: the same size measured either way"};
}

namespace {
void add_packed_made(Manifest& m, const fs::path& root_in, PackReport* report, const ItemFinder* items, bool item_hashes, const PlaceCoder* coder,
                     double rope_seconds, uint32_t rope_newest, bool trim, bool pieces, bool optimise_archives, bool binary, bool gzip,
                     bool v20_on, bool v21_on, bool v22_on);

// The instructions read back as installing will, every file decoded and compared (said, and timed:
// a file carried by mixing takes here what it takes to install; enwik8's, about two minutes, was
// unaccounted for). Apart from the making, so that none of the making's buffers (every file's bytes,
// their ways, pieces, scripts and streams, several times what was read) is still held while the
// instructions and the files they give back are (the memory pass of 7 November 2026).
void read_back(Manifest& m, PackReport* report)
{
    std::vector<uint8_t> whole = m.file();
    if (report && m.binary)
    {
        const size_t carried = m.streams.size() + m.items_carried.size() + (m.roped ? m.rope_carried.size() : 0);
        report->head_bytes = whole.size() - carried;
    }
    // The files' own bytes are let go while the instructions are read back, and taken back from
    // what reading gives once every file of it is checked against the listing's size and SHA-256,
    // as installing checks them (an item's "-": the tree's SHA-256, checked as it is read): so the
    // files are not held twice at the read-back's peak, and the manifest ends as it was.
    const uint64_t total = m.contents.size();
    std::vector<uint8_t>().swap(m.contents);
    progress("reading them back, as installing will: every file decoded and compared");
    Manifest back = [&] {
        const timings::Scope t("pack.read-back");
        return Manifest::parse(std::string_view(reinterpret_cast<const char*>(whole.data()), whole.size()), &whole);
    }();
    auto fault = [] { return std::runtime_error("packing the installer did not give its files back (a fault in the packer)"); };
    if (back.contents.size() != total || back.entries.size() != m.entries.size()) throw fault();
    std::vector<std::pair<size_t, uint64_t>> at; // each file's entry and where its bytes start
    uint64_t from = 0;
    for (size_t k = 0; k < m.entries.size(); ++k)
    {
        const ManifestEntry &a = m.entries[k], &b = back.entries[k];
        if (a.dir != b.dir || a.path != b.path || a.size != b.size || a.sha256 != b.sha256) throw fault();
        if (a.dir) continue;
        at.emplace_back(k, from);
        from += a.size;
    }
    if (from != total) throw fault();
    std::vector<char> wrong(at.size(), 0);
    for_each_index(at.size(), pack_threads(), [&](size_t i) {
        const ManifestEntry& e = m.entries[at[i].first];
        if (m.items && e.sha256 == "-") return;
        Sha256 h; // (in place: no copy of the file)
        h.update(std::span<const uint8_t>(back.contents.data() + at[i].second, size_t(e.size)));
        wrong[i] = Sha256::hex(h.finish()) != e.sha256;
    });
    for (const char w : wrong)
        if (w) throw fault();
    m.contents = std::move(back.contents);
}
} // namespace

void add_packed(Manifest& m, const fs::path& root_in, PackReport* report, const ItemFinder* items, bool item_hashes, const PlaceCoder* coder,
                double rope_seconds, uint32_t rope_newest, bool trim, bool pieces, bool optimise_archives, bool binary, bool gzip,
                bool v20_on, bool v21_on, bool v22_on)
{
    PackReport r;
    add_packed_made(m, root_in, &r, items, item_hashes, coder, rope_seconds, rope_newest, trim, pieces, optimise_archives, binary, gzip, v20_on, v21_on, v22_on);
    if (!r.kept_v3) read_back(m, &r);
    if (report) *report = std::move(r);
}

namespace {
void add_packed_made(Manifest& m, const fs::path& root_in, PackReport* report, const ItemFinder* items, bool item_hashes, const PlaceCoder* coder,
                     double rope_seconds, uint32_t rope_newest, bool trim, bool pieces, bool optimise_archives, bool binary, bool gzip,
                     bool v20_on, bool v21_on, bool v22_on)
{
    const timings::Scope t_all("pack.all");
    // The draft switch on (draft.hpp): where the newest is asked for, the draft's is made.
    if (draft_on() && rope_newest == kNewestRope) rope_newest = kDraftRope;
    // v34 asked for (or newer), before anything below holds rope_newest to the rope's own versions: the
    // x86 filter restarted at each program goes by it (frozen 12 November 2026; it was the draft switch).
    const bool v34_asked = rope_newest >= 17;
    // Every file's bytes, checked against the walk: from the contents where a v3 manifest has them,
    // else read from the folder (the current one, for a file named without one).
    std::vector<ManifestEntry*> files;
    for (ManifestEntry& e : m.entries)
        if (!e.dir) files.push_back(&e);
    std::vector<std::vector<uint8_t>> bytes(files.size());
    size_t at = 0;
    const bool have = m.with_contents && !m.packed && m.contents.size() == m.bytes;
    const fs::path root = have ? fs::path() : fs::absolute(root_in.empty() ? fs::path(".") : root_in).lexically_normal();
    for (size_t i = 0; i < files.size(); ++i)
    {
        const ManifestEntry& e = *files[i];
        if (have)
        {
            bytes[i].assign(m.contents.begin() + std::ptrdiff_t(at), m.contents.begin() + std::ptrdiff_t(at + e.size));
            at += size_t(e.size);
        }
        else bytes[i] = read_file_bytes(root / fs::path(std::u8string(e.path.begin(), e.path.end())));
        if (bytes[i].size() != e.size) throw std::runtime_error(e.path + " changed while the folder was being read");
    }
    // Each against the walk's SHA-256, on every core (it was one file at a time, as each was read).
    {
        std::vector<char> changed(files.size(), 0);
        for_each_index(files.size(), pack_threads(), [&](size_t i) { changed[i] = sha256_hex(bytes[i]) != files[i]->sha256; });
        for (size_t i = 0; i < files.size(); ++i)
            if (changed[i]) throw std::runtime_error(files[i]->path + " changed while the folder was being read");
    }
    // v33 draft (2 November 2026, Edward: "a nested folder or game with countless duplicate assets,
    // or even just a folder with 100 of the same images in"): a file with the same bytes as one
    // before it in the listing (by their SHA-256, which the walk has made) is carried as a copy of it,
    // "copy K", decided before anything else, so nothing after looks at it: not recoded, not
    // searched, not packed, wherever in the folder its first is and whatever way that is carried.
    // (Without it, 100 copies of a 1.2 MB JPEG came to the size of one only because they lay
    // within LZMA2's window of each other, after LZMA2 had packed all 118 MB of their forms.)
    // (Only where the newest instructions are made, in bytes, as the rope's own versions below: a
    // listing written as text, --v5 and the like, holds no copies or spans. Found by CI step 10 at
    // v33's freeze.)
    const bool newest_made = binary && gzip && v20_on && v21_on && v22_on && m.compact;
    const bool copy_way_on = rope_newest >= 16 && newest_made;
    std::mutex words_missing_mx; // (why mixing's word list could not be had, the first time: the report says so)
    std::string words_missing;
    const bool spans_on = rope_newest >= 16 && newest_made; // v33 draft: binary a text writes out carried decoded (spans-v1)
    std::unordered_map<std::string, std::vector<uint8_t>> brunsli_kept; // a JPEG found written in a text: its brunsli form, by its SHA-256
    size_t spans_files = 0;
    uint64_t spans_bytes = 0;
    std::unordered_map<std::string, std::string> copy_of; // a copy's path, its first's
    if (copy_way_on)
    {
        std::unordered_map<std::string, std::string> first_with;
        for (const ManifestEntry* f : files)
        {
            if (f->member || f->size < 32 || f->sha256.empty()) continue; // (a file under 32 bytes costs no more as it is)
            if (const auto [it, fresh] = first_with.emplace(f->sha256, f->path); !fresh) copy_of.emplace(f->path, it->second);
        }
    }

    // v14, "Archive and Compressed Formats" (asked for, never by default): an xz file remade exactly from
    // what it holds where liblzma does that, its contents carried; else, and a 7z always (Sieve has
    // no 7-Zip encoder), the archive carried as its contents, in a folder (or file) named after it,
    // and said so. Where that name is taken, or the archive cannot be read, it stays as it is.
    std::vector<std::vector<uint8_t>> original(files.size()); // a remade file's own bytes
    m.unpacked.clear();
    m.archives = false;
    const bool gzip_remake = binary && gzip; // v17's (a binary head's): gzip remade exactly
    const bool newer_archives = gzip_remake;  // v19's, with the newest (bzip2 and zstd)
    const bool v20 = gzip_remake && v20_on; // v20's (lz4, brotli, lzma, lzip, libarchive's)
    const bool v21 = v20 && v21_on;         // v21's (gzip, zip and 7z made again from a skeleton)
    const bool v22 = v21 && v22_on;         // v22's (a RAR made again by the machine's own rar)
    // v23's (rope-wave-v6, the triangle): only where the newest instructions are made, in bytes; else
    // the rope's search stops at v5.
    if (!(v22 && binary && m.compact)) rope_newest = std::min<uint32_t>(rope_newest, 5);
    // v24's (mix-v1): rope_newest 7 asks for mixing too (made only where v23 would be); the rope's
    // own newest version is 6.
    const bool mix_on = rope_newest >= 7;
    // v25's (a PNG made again from its skeleton): rope_newest 8, made only where v24 would be.
    const bool png_on = rope_newest >= 8 && v21;
    // v26's (mix-v2 in mix-v1's place): rope_newest 9, made only where v24 would be.
    const bool mix2_on = rope_newest >= 9;
    // v27's (mix-v3: mix-v2 with a word list, for text): rope_newest 10, made only where v26 would be.
    const bool mix3_on = rope_newest >= 10;
    // v28's (mix-v4: v2 and v3 without sse-v1's stages, retired): rope_newest 11, in their place.
    const bool mix4_on = rope_newest >= 11;
    // v29's (the lzma2 stream mixed by mix-v4 where that is smaller): rope_newest 12.
    const bool mix_stream_on = rope_newest >= 12;
    // v30's (files mixed together in groups, decoded at once): rope_newest 13, in v29's together's place.
    const bool mix_groups_on = rope_newest >= 13;
    // v32: mixing's word list scowl-en-80 with each word counted by how common it is
    // ("F80"), in scowl-en-60's place. Measured on five English texts
    // against scowl-en-60: 1.8% to 8.8% smaller (Don Quixote's first 800 KB 193,808 bytes to 188,719).
    const bool by_use_on = mix4_on && rope_newest >= 15;
    // v32: mixing weighs a PNG's pixels as a picture of the shape its recipe gives
    // (recipe_shape), a way every reader since v26 reads (ROADMAP D.2).
    const bool pixels_shape_on = mix2_on && rope_newest >= 15;
    const uint32_t word_size = by_use_on ? 80 : 60, word_key = by_use_on ? (80 | kMixWordsByUse) : 60;
    // v31's: an archive made again from its skeleton with what it holds carried as its own files
    // (each its own way, in the groups), and whether unpacking pays judged by mixing too.
    const bool members_on = rope_newest >= 14 && v21;
    // v32: a file carried as its differences from another.
    const bool delta_on = rope_newest >= 15 && v21;
    // v32: a JPEG carried as its brunsli form and made again exactly.
    const bool jpeg_on = rope_newest >= 15 && v21;
    // v32: with permanent, a PNG installed as the same picture re-saved at its
    // smallest.
    const bool pngr_on = png_on && rope_newest >= 15;
    // v32: a PNG made again exactly with its rows carried unfiltered ("skr").
    const bool skr_on = png_on && rope_newest >= 15;
    // v34 (6 November 2026): a GIF made again from its skeleton and its frames' colour indices,
    // where compress-style LZW gives it back exactly (gif_lzw.hpp); temporary only, as "sk" is.
    const bool gif_on = rope_newest >= 17 && v21 && newest_made;
    // v34 (8 November 2026): a WAV made again from its samples as FLAC codes them, and the rest of
    // the file as it was (flac_wav.hpp); temporary only, as "gif" is. How hard libFLAC works follows the
    // priority: Size, Balanced, Decoding speed.
    const bool flac_on = gif_on;
    // v34 (7 November 2026): a program mixed with the x86 instruction model (mix-v4's E1).
    const bool instructions_on = rope_newest >= 17 && newest_made;
    // v32: every .sieve in bytes at the newest is v32, for its smaller head (taken here:
    // rope_newest is held to the rope's own versions below).
    const bool v32_head_on = rope_newest >= 15;
    // v33 (the draft: draft.hpp, made only with the switch on, 2 November 2026): mixing's match model may take its ways (mix-v4's
    // R1, M4, C2), weighed on a file's start: none, C2, or all three, the smallest kept. Measured
    // (docs/ODDITIES.md): Silesia's mozilla mixed whole 13,778,604 bytes, with all three 13,318,505,
    // under LZMA2's 13,376,180; 8 MiB of its programs 3.5% smaller, 4 MiB of Sieve's 3.4%; Don
    // Quixote 1.2% larger with all three and 0.2% smaller with C2 alone; a screenshot a little larger
    // (so weighed, not always on).
    const bool match_ways_on = mix4_on && rope_newest >= 16; // (v33's own number: still on once v33 is frozen and the draft moves on)
    g_table_floor = mix4_on && rope_newest >= 16; // (mixing's tables at least B20 from 32 KiB: mix4_for)
    // v33 draft (2 November 2026): a file of a repeating byte or pattern carried as its segments ("runs").
    const bool runs_way_on = rope_newest >= 16;
    const bool palette_on = rope_newest >= 16; // v33 draft: a picture of 256 colours or fewer mixed as its palette (mix-v4's P)
    // v33 (reopened 3 November 2026): a web text mixed with the model primed on MDN's examples (W1).
    const bool primer_on = mix4_on && rope_newest >= 16;
    // (code_out: where the trials mixed the whole file, at the very parameters returned (a file of 256
    // KiB or less, its table the same size), the winning trial's code, which is the code mixing it
    // whole would make: the same bytes, the same parameters, the same word list. 4 November 2026
    // review: it was made a second time, a third of the calls on a folder of sources.)
    auto with_ways = [&](Mix4Params mp, std::span<const uint8_t> f, const MixDictionary* words,
                         std::shared_ptr<const std::vector<uint8_t>>* code_out = nullptr) {
        if (!match_ways_on || f.size() < 4096) return mp;
        // (Under a palette, whole pixels: P is only for them.)
        const size_t sample = std::min<size_t>(f.size(), size_t(256) << 10);
        const std::span<const uint8_t> start = f.first(mp.palette ? sample - sample % mp.channels : sample);
        // (Each file's start is weighed twice, in its test and when it is mixed whole: the same bytes
        // and shape, so the answer is kept, by thread, for the second.)
        uint64_t key = 1469598103934665603ull ^ (uint64_t(start.size()) << 1) ^ uint64_t(mp.width) * 0x9E3779B97F4A7C15ull ^ uint64_t(mp.channels) << 40 ^
                       uint64_t(reinterpret_cast<uintptr_t>(words)) * 31 ^ uint64_t(mp.x86) << 62 ^ uint64_t(mp.palette) << 48 ^ uint64_t(mp.primer) << 58 ^ uint64_t(mp.instructions) << 57 ^
                       uint64_t(f.size() > (size_t(4) << 20)) << 59;
        for (const uint8_t b : start) key = (key ^ b) * 1099511628211ull;
        struct Weighed
        {
            bool recover;
            uint32_t min_match, candidates;
            std::shared_ptr<const std::vector<uint8_t>> code; // (the whole file's, where the trials mixed it whole)
        };
        thread_local std::unordered_map<uint64_t, Weighed> weighed;
        if (const auto hit = weighed.find(key); hit != weighed.end())
        {
            mp.recover = hit->second.recover, mp.min_match = hit->second.min_match, mp.candidates = hit->second.candidates;
            // (Only for a file that is its start: a longer file beginning with the same 256 KiB has the
            // same key and another code.)
            if (code_out && start.size() == f.size()) *code_out = hit->second.code;
            return mp;
        }
        if (weighed.size() > 256) weighed.clear();
        Mix4Params best = mp, s = mp;
        s.table_bits = mix4_for(start.size()).table_bits;
        // (The whole file is its start, and the trials' table is the whole's: the winner's code kept.)
        const bool whole = start.size() == f.size() && s.table_bits == mp.table_bits;
        // (The three trials at once, where this file's share of the cores allows: none, C2, and all
        // three, compared in that order as before, so the same choice. 6 November 2026: one after
        // another they were most of a single file's making, prose.md 2.8 s of 3.8.)
        Mix4Params trial[3] = {s, s, s};
        trial[1].candidates = trial[2].candidates = 2;
        trial[2].recover = true, trial[2].min_match = 4;
        std::vector<uint8_t> codes[3];
        for_each_index(3, pack_threads(), [&](size_t k) { codes[k] = mix4_code(start, trial[k], words); });
        std::vector<uint8_t> least_code = std::move(codes[0]);
        uint64_t least = least_code.size();
        for (const int k : {1, 2})
        {
            const Mix4Params& t = trial[k];
            if (const uint64_t n = codes[k].size(); n < least)
            {
                least = n, best = mp, best.candidates = 2, best.recover = t.recover, best.min_match = t.min_match;
                if (whole) least_code = std::move(codes[k]);
            }
        }
        // All three, chosen on the start of a file over 4 MiB, weighed again against C2 alone on its
        // first 4 MiB (3 November 2026). R1 and M4's cost shows only once a file runs to some MiB:
        // on Silesia's samba the first 256 KiB and 1 MiB came out smaller with all three and the
        // first 4 MiB 5.3% larger, and whole, all three made 3,342,227 bytes against C2's 3,277,334;
        // enwik8 21,870,393 against 21,431,822. On the five Silesia files over 4 MiB where all three
        // win whole (mozilla, osdb, x-ray, sao, ooffice), the first 4 MiB said so too.
        std::shared_ptr<const std::vector<uint8_t>> carried; // (the whole file's code, where the winner was carried on)
        if (best.recover && f.size() > (size_t(4) << 20) && !stop_requested())
        {
            const size_t more = size_t(4) << 20;
            const std::span<const uint8_t> first = f.first(mp.palette ? more - more % mp.channels : more);
            Mix4Params c2 = mp, all = best;
            c2.table_bits = all.table_bits = mix4_for(first.size()).table_bits;
            c2.candidates = 2;
            size_t sizes[2] = {0, 0};
            // (12 November 2026, the mixing speed pass: where the trials' runs are the whole file's own
            // start, the same parameters and tables and the same bytes, the winner is carried on to the
            // file's end rather than the whole mixed again from its first byte (Mix4Run): the same code,
            // 4 MiB less mixed. A program's bytes go through the x86 filter first, and the first 4 MiB
            // filtered alone must be the whole's first 4 MiB filtered, or this is not done.)
            bool carry = code_out && !mp.palette && !mp.primer && c2.table_bits == mp.table_bits;
            std::vector<uint8_t> whole_filtered;
            std::span<const uint8_t> whole_bytes = f;
            if (carry && mp.x86)
            {
                whole_filtered.assign(f.begin(), f.end());
                x86_filter(whole_filtered, true);
                std::vector<uint8_t> first_filtered(first.begin(), first.end());
                x86_filter(first_filtered, true);
                carry = std::equal(first_filtered.begin(), first_filtered.end(), whole_filtered.begin());
                whole_bytes = whole_filtered;
            }
            if (carry)
            {
                std::optional<Mix4Run> runs[2];
                for_each_index(2, pack_threads(), [&](size_t k) {
                    runs[k].emplace(k == 0 ? c2 : all, f.size(), words);
                    runs[k]->feed(whole_bytes.first(first.size()));
                    sizes[k] = runs[k]->size_if_ended();
                });
                const size_t won = sizes[0] <= sizes[1] ? 0 : 1;
                runs[1 - won].reset(); // (its tables let go before the rest is mixed)
                runs[won]->feed(whole_bytes.subspan(first.size()));
                carried = std::make_shared<const std::vector<uint8_t>>(runs[won]->end());
            }
            else
                for_each_index(2, pack_threads(), [&](size_t k) { sizes[k] = mix4_code(first, k == 0 ? c2 : all, words).size(); });
            if (sizes[0] <= sizes[1]) best.recover = false, best.min_match = 6;
        }
        std::shared_ptr<const std::vector<uint8_t>> kept;
        if (whole) kept = std::make_shared<const std::vector<uint8_t>>(std::move(least_code));
        if (code_out) *code_out = carried ? carried : kept; // (the carried code is this file's alone: not kept by its start below)
        weighed[key] = {best.recover, best.min_match, best.candidates, std::move(kept)};
        return best;
    };
    // v33 (reopened 3 November 2026, W1): files mixed together (a group, the mixed stream) primed on
    // MDN's examples where they are web text and their start comes out smaller so. (Without it, two
    // pages that v32 mixed as a group came out larger at v33: one primed alone beat the group
    // unprimed, 710 bytes against v32's 692.)
    auto primer_for = [&](std::span<const uint8_t> start, const MixDictionary* words) -> uint32_t {
        if (!primer_on || !text_like(start) || !web_like(start) || stop_requested()) return 0;
        try
        {
            Mix4Params s = mix4_for(start.size(), 0, 1, words ? word_size : 0, words && by_use_on);
            const uint64_t without = mix4_code(start, s, words).size();
            s.primer = 1;
            return mix4_code(start, s, words).size() < without ? 1 : 0;
        }
        catch (const std::exception&)
        {
            return 0; // (no primer to be had here: without it)
        }
    };
    using PngMaker = std::optional<std::pair<std::vector<uint8_t>, std::string>> (*)(const std::vector<uint8_t>&);
    const std::vector<PngMaker> png_makers{png_by_stb, skr_on ? png_by_skeleton_unfiltered : png_by_skeleton};
    // (Each maker's result for a PNG, and its re-saving, kept by the PNG's SHA-256 where the folder
    // holds another file of the same bytes, so a copy of a PNG takes what its first was made into
    // rather than making it again; a PNG with no copy is kept no longer than it is used.)
    std::unordered_map<std::string, size_t> listed_times;
    for (const ManifestEntry& x : m.entries)
        if (!x.dir && !x.sha256.empty()) ++listed_times[x.sha256];
    std::unordered_map<std::string, std::optional<std::pair<std::vector<uint8_t>, std::string>>> png_made_by;
    // (A PNG's makers' results made a batch ahead, on the threads, by the step below that opens
    // archives (prepare_from): taken here once, by the file's bytes, where they are.)
    std::mutex png_ahead_mx;
    std::unordered_map<std::string, std::optional<std::pair<std::vector<uint8_t>, std::string>>> png_ahead; // (maker and the bytes' address)
    // (A zip's skeleton and what it holds, made a batch ahead the same way, and whether they make the
    // zip again: by the bytes' address, taken once. 7 November 2026.)
    struct ZipAhead
    {
        std::vector<uint8_t> whole;
        size_t skeleton = 0;
        bool remakes = false;
    };
    std::unordered_map<std::string, std::optional<ZipAhead>> zip_ahead;
    auto png_ahead_key = [](size_t maker, const std::vector<uint8_t>& b) {
        return std::to_string(maker) + ":" + std::to_string(reinterpret_cast<uintptr_t>(b.data())) + ":" + std::to_string(b.size());
    };
    auto png_made_with = [&](size_t maker, const std::vector<uint8_t>& b, const std::string& sha) {
        const bool copied = !sha.empty() && listed_times[sha] > 1;
        const std::string key = std::to_string(maker) + sha;
        if (copied)
            if (auto it = png_made_by.find(key); it != png_made_by.end()) return it->second;
        {
            std::lock_guard<std::mutex> lock(png_ahead_mx);
            if (auto it = png_ahead.find(png_ahead_key(maker, b)); it != png_ahead.end())
            {
                std::optional<std::pair<std::vector<uint8_t>, std::string>> x = std::move(it->second);
                png_ahead.erase(it);
                if (copied) png_made_by.emplace(key, x);
                return x;
            }
        }
        std::optional<std::pair<std::vector<uint8_t>, std::string>> x;
        {
            const timings::Scope t(maker == 0 ? "pack.png.stb" : "pack.png.skeleton"); // (stb's encoder tried, or preflate)
            x = png_makers[maker](b);
        }
        if (copied) png_made_by.emplace(key, x);
        return x;
    };
    std::unordered_map<std::string, std::optional<PngResaved>> png_resaved_by;
    auto png_resave_kept = [&](const std::vector<uint8_t>& b, const std::string& sha) {
        const bool copied = !sha.empty() && listed_times[sha] > 1;
        if (copied)
            if (auto it = png_resaved_by.find(sha); it != png_resaved_by.end()) return it->second;
        auto x = png_resave(b);
        if (copied) png_resaved_by.emplace(sha, x);
        return x;
    };
    size_t pngs_resaved = 0, gifs_opened = 0, gif_frames = 0, wavs_opened = 0, sounds_to_flac = 0, flacs_recoded = 0, lossless_need_ffmpeg = 0, pdfs_opened = 0, tiffs_opened = 0, zlib_opened = 0, pcxs_opened = 0, mp3s_opened = 0;
    // (v34: an opened TIFF's shape, its pixels' width and bytes a pixel, for mixing to weigh)
    std::map<std::string, std::pair<uint32_t, uint32_t>> tiff_shapes;
    uint64_t wav_bytes = 0, sound_flac_was = 0, sound_flac_now = 0;
    uint64_t png_bytes = 0, png_resaved_bytes = 0;
    bool png_made = false;
    rope_newest = std::min<uint32_t>(rope_newest, 6);
    m.remake_gz = false;
    m.more_archives = false;
    m.v20 = false;
    m.v21 = false;
    m.v22 = false;
    m.v25 = false;
    std::vector<std::string> rar_said; // v22: what came of each RAR tried
    // (SIEVE_ARCHIVES_ALWAYS=1 in the environment: every archive Sieve can read is carried as its contents
    // or remade, smaller or not, so the CI can test each reader on the small archives it has.)
    const char* always_env = std::getenv("SIEVE_ARCHIVES_ALWAYS");
    const bool archives_always = always_env && std::string(always_env) == "1";
    // v31: made again exactly (temporary), carried as what it holds (permanent), or either.
    // Optimise Search (0.13.78, Edward: route the formats rather than hint at the box): temporary,
    // which installs every file byte for byte, is taken for every compressed file Sieve can make
    // again exactly, ticked or not; each is still opened only where that is clearly smaller (worth,
    // below; a JPEG where its brunsli form is), so it is never larger. Prioritise Decoding Speed
    // forks it (Edward): with it, what an opened file holds is carried by LZMA2 or the rope, never
    // mixed, as every file is then. (Images, 6 November 2026: PNGs' pixels mixed as pictures made it
    // 37% smaller, and twenty times slower to make and fifteen to install.) Never permanent, which
    // changes what is installed: that stays the person's to tick. Nor a RAR: making one again needs
    // the machine's own rar, at a version that gives it back, so another machine might not install it.
    const bool asked = optimise_archives; // (a box ticked)
    const bool routed = optimise_search();
    if (routed) optimise_archives = true;
    // (Sound as FLAC is weighed where archives are: each file, as it is read.) It alone decides how
    // sound is taken (pack.hpp's SoundMode), not the archives' boxes: temporary's ways that give a file
    // back byte for byte ("flac", "pmp"), on by default; permanent's .flac, asked for by name.
    const SoundMode sound = sound_mode();
    const bool sound_exact = flac_on && sound != SoundMode::off;
    const bool flac_files = flac_on && sound == SoundMode::permanent;
    if (flac_files) optimise_archives = true;
    // (A sound file, as Sound as FLAC's mode takes it: a run with none, and no archive box ticked, is
    // not weighed file by file for it.)
    auto sound_like = [&](const std::vector<uint8_t>& f) {
        return sound_exact && (is_sound(f) || (instructions_on && is_mp3(f)) || (flac_files && (is_flac(f) || *lossless_sound_name(f))));
    };
    const bool sound_step = sound_exact && std::any_of(bytes.begin(), bytes.end(), [&](const std::vector<uint8_t>& f) { return sound_like(f); });
    const bool temporary_ok = (asked && compressed_temporary()) || routed, permanent_ok = asked && compressed_permanent();
    // (and only with Optimise Search unticked: while it routes temporary, temporary's box is greyed,
    // so a tick left from before could not be taken back, and a RAR made so warns the person to)
    const bool rar_ok = asked && compressed_temporary() && !routed;
    if ((optimise_archives || spans_on || sound_step) && m.compact)
    {
        const timings::Scope t_step("pack.archives.step"); // (archives opened and spans decoded, file by file)
        std::unordered_set<std::string> taken;
        for (const ManifestEntry& e : m.entries) taken.insert(e.dir && !e.path.empty() && e.path.back() == '/' ? e.path.substr(0, e.path.size() - 1) : e.path);
        const bool one = m.one_file_root();
        std::vector<ManifestEntry> entries;
        std::vector<std::vector<uint8_t>> carried, kept;
        size_t fi = 0;
        // (known: the SHA-256 of what the file installs as, where that is the walk's file read
        // above, whose hash the walk has made already; else it is worked out here.)
        auto add_file = [&](ManifestEntry e, std::vector<uint8_t> b, std::vector<uint8_t> orig, const std::string& known = {}) {
            e.size = (orig.empty() ? b : orig).size();
            e.sha256 = known.empty() ? sha256_hex(orig.empty() ? b : orig) : known;
            entries.push_back(std::move(e));
            carried.push_back(std::move(b));
            kept.push_back(std::move(orig));
        };
        std::unordered_set<std::string> dirs; // the folders listed, each ending in '/'
        for (const ManifestEntry& e : m.entries)
            if (e.dir) dirs.insert(e.path);
        auto add_dir = [&](const std::string& d) { // d ends in '/'
            if (!dirs.insert(d).second) return;
            ManifestEntry de;
            de.dir = true;
            de.path = d;
            entries.push_back(de);
            carried.emplace_back();
            kept.emplace_back();
        };
        auto add_dirs = [&](const std::string& path) { // every folder above path
            for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1)) add_dir(path.substr(0, at + 1));
        };
        // Every file's SHA-256, so a span decoded below that is the same bytes as a file of the
        // folder is weighed as the copy it will be carried as (4 November 2026: a page holding a
        // picture in base64 beside the same picture as a file, mixed whole under Try every way, was
        // 43,817 bytes larger than the same folder prioritised for decoding, where it was decoded).
        std::unordered_set<std::string> folder_shas;
        for (const ManifestEntry& e : m.entries)
            if (!e.dir) folder_shas.insert(e.sha256);
        // What each file's weighing here reads that is its own alone, worked out on the threads a batch
        // ahead of the loop below (IDEAS 19.120 (c)): LZMA2's estimate of the file (kept by its bytes,
        // so asked again below, not made again) and the spans of binary written as text it holds. The
        // loop still takes every file in order, so the same choices. (A batch: four files a thread, at
        // most 64 MiB together, so a folder's spans are not all held at once.)
        // (A text's spans with what their weighing needs: the skeleton, the bytes joined that LZMA2 or
        // mixing would carry, the JPEGs among them as their brunsli forms, and the four figures.)
        struct SpansAhead
        {
            std::vector<spans::Span> found;
            std::vector<uint8_t> sk;
            std::vector<std::pair<std::string, std::vector<uint8_t>>> brunsli; // (a JPEG's SHA-256, its form)
            uint64_t jpegs = 0, eb = 0, ej = 0;
            double rb = -1, rj = -1;
        };
        std::vector<std::optional<SpansAhead>> spans_ahead(bytes.size());
        // Mixing's gain over LZMA2 on a sample of 1 MiB in 8 stretches evenly across `inner` (-1 where
        // mixing is not weighed); see mixed_estimate below.
        auto mixed_ratio = [&](const std::vector<uint8_t>& inner) -> double {
            if (!members_on || prioritise_decoding() || inner.size() < (size_t(64) << 10)) return -1;
            const size_t each = std::min<size_t>(inner.size(), size_t(1) << 20) / 8;
            std::vector<uint8_t> smp;
            for (size_t k = 0; k < 8; ++k)
            {
                const size_t at = (inner.size() - each) * k / 7;
                smp.insert(smp.end(), inner.begin() + std::ptrdiff_t(at), inner.begin() + std::ptrdiff_t(at + each));
            }
            const double code = double(mix4_code(smp, mix4_for(smp.size())).size()), lz = double(std::max<uint64_t>(1, estimate(smp)));
            return std::min(1.0, code / lz);
        };
        auto weigh_spans = [&](const std::vector<uint8_t>& b) -> std::optional<SpansAhead> {
            SpansAhead a;
            a.found = spans::spans_of(b, 48);
            if (a.found.empty()) return std::nullopt;
            a.sk = spans::skeleton_of(b, a.found);
            std::vector<uint8_t> joined = a.sk;
            for (const spans::Span& x : a.found)
            {
                // The same bytes as a file of the folder: carried as the other's (a copy, or
                // its lines), so it costs next to nothing; the 8 bytes below are its share.
                if (folder_shas.count(sha256_hex(x.bytes))) continue;
                // A JPEG reaches brunsli below, as a file does: its form made now, for the
                // weighing, and kept for the JPEG step by its SHA-256.
                // (Only with an archives box, where the JPEG step runs.)
                if (jpeg_on && optimise_archives && x.bytes.size() >= 1024 && is_jpeg(x.bytes))
                    if (auto form = jpeg_to_brunsli(x.bytes); form && form->size() < x.bytes.size())
                    {
                        a.jpegs += form->size();
                        a.brunsli.emplace_back(sha256_hex(x.bytes), std::move(*form));
                        continue;
                    }
                joined.insert(joined.end(), x.bytes.begin(), x.bytes.end());
            }
            // Weighed as the archives are: LZMA2's estimate, or mixing's where that is less,
            // of the file as it is and of the skeleton and its members.
            // (The four at once, on the threads: each alone took seconds on a large text, one
            // after another; the same values, put together as mixed_estimate does.)
            for_each_index(4, pack_threads(), [&](size_t k) {
                if (k == 0) a.eb = estimate(b);
                else if (k == 1) a.ej = estimate(joined);
                else if (k == 2) a.rb = mixed_ratio(b);
                else a.rj = mixed_ratio(joined);
            });
            return a;
        };
        size_t ahead_to = 0;
        auto prepare_from = [&](size_t from) {
            if (from < ahead_to || from >= bytes.size()) return;
            size_t to = from;
            uint64_t total = 0;
            const size_t most = size_t(std::max(1u, pack_threads())) * 4;
            while (to < bytes.size() && to - from < most && (to == from || total + bytes[to].size() <= (uint64_t(64) << 20))) total += bytes[to++].size();
            {
                std::lock_guard<std::mutex> lock(png_ahead_mx);
                png_ahead.clear(); // (the batch before's, each taken or not wanted: its files are done)
                zip_ahead.clear();
            }
            std::atomic<uint64_t> held{0}; // (a PNG's pixels held ahead: at most 256 MiB at once)
            for_each_index(to - from, pack_threads(), [&](size_t k) {
                const std::vector<uint8_t>& f = bytes[from + k];
                if (stop_requested()) return;
                // (not a WAV FLAC will code: it is weighed on a sample first, in the loop)
                // (the same test as the loop's wav_first: review of 9 November 2026, a WAV with the archives'
                // permanent alone was estimated whole here, 41 s against 19)
                if (optimise_archives && !f.empty() && !((sound_exact && is_sound(f)) || (flac_files && is_flac(f)))) (void)estimate(f);
                if (spans_on && f.size() >= 256) spans_ahead[from + k] = weigh_spans(f);
                // A zip, as the loop tries it: its skeleton (preflate on each member's deflate) and whether
                // it gives the zip back; and a 7z's contents read, LZMA2's estimate of them made (kept by
                // their bytes, for the weighing below).
                if (optimise_archives && v21 && temporary_ok && f.size() >= 4 && f[0] == 'P' && f[1] == 'K' && f[2] == 3 && f[3] == 4)
                {
                    std::optional<ZipAhead> z;
                    if (auto sk = zip_skeleton(f))
                    {
                        ZipAhead a;
                        a.whole = sk->inner(a.skeleton);
                        if (held.fetch_add(a.whole.size()) + a.whole.size() <= (uint64_t(256) << 20))
                        {
                            a.remakes = deflate_skeleton_remake(a.whole, a.skeleton) == f;
                            z = std::move(a);
                        }
                    }
                    if (z || held.load() <= (uint64_t(256) << 20))
                    {
                        std::lock_guard<std::mutex> lock(png_ahead_mx);
                        zip_ahead[png_ahead_key(0, f)] = std::move(z);
                    }
                }
                if (optimise_archives && v21 && temporary_ok && sieve::install::is_7z(f))
                    try
                    {
                        std::vector<uint8_t> joined;
                        for (const auto& in : sieve::install::read_7z(f)) joined.insert(joined.end(), in.bytes.begin(), in.bytes.end());
                        if (!joined.empty()) (void)estimate(joined);
                    }
                    catch (const std::exception&)
                    {
                        // (read again below, where it says so)
                    }
                // A PNG, as the loop tries it: stb's way, and its skeleton's only where stb's gives it
                // no way back; what each makes weighed by LZMA2 too (kept by its bytes).
                if (optimise_archives && png_on && is_png(f))
                    for (size_t mk = 0; mk < png_makers.size(); ++mk)
                    {
                        auto x = png_makers[mk](f);
                        if (x)
                        {
                            if (held.fetch_add(x->first.size()) + x->first.size() > (uint64_t(256) << 20)) break; // (made again in the loop)
                            (void)estimate(x->first);
                        }
                        std::lock_guard<std::mutex> lock(png_ahead_mx);
                        const bool made = x.has_value();
                        png_ahead[png_ahead_key(mk, f)] = std::move(x);
                        if (made) break;
                    }
            });
            ahead_to = to;
        };
        // v34: the sound files' FLAC coding, each on its own, on every core, before the loop (a WAV
        // over 64 MiB is a batch of its own above, so would be coded one at a time): what each will be
        // asked for, kept while their bytes stay under 512 MiB (any past that is coded in the loop).
        struct SoundAhead
        {
            bool done = false, open_tried = false;            // (open_tried: whether `opened` was asked for)
            std::optional<WavOpened> opened;                  // temporary's "flac"
            std::optional<std::vector<uint8_t>> as_flac, recoded; // Sound as FLAC's
            std::string lossless_why;                         // (why a WavPack, APE, TTA or ALAC was not)
        };
        std::vector<SoundAhead> sound_ahead(bytes.size());
        const int sound_effort = priority() == Priority::size ? 2 : priority() == Priority::balanced ? 1 : 0;
        if (sound_exact && (optimise_archives || sound_step) && !stop_requested())
        {
            const timings::Scope t("pack.flac.ahead");
            std::vector<size_t> sounds;
            for (size_t k = 0; k < bytes.size(); ++k)
                if (is_sound(bytes[k]) || (flac_files && (is_flac(bytes[k]) || *lossless_sound_name(bytes[k])))) sounds.push_back(k);
            std::atomic<uint64_t> held{0};
            for_each_index(sounds.size(), pack_threads(), [&](size_t i) {
                const std::vector<uint8_t>& f = bytes[sounds[i]];
                if (stop_requested() || held.fetch_add(f.size()) + f.size() > (uint64_t(512) << 20)) return;
                SoundAhead& a = sound_ahead[sounds[i]];
                if (flac_files && is_flac(f)) a.recoded = flac_recoded(f, sound_effort);
                if (flac_files && is_sound(f)) a.as_flac = sound_as_flac(f, sound_effort);
                else if (flac_files && *lossless_sound_name(f)) a.as_flac = lossless_as_flac(f, sound_effort, &a.lossless_why);
                // (Where Sound as FLAC's file is smaller, the loop almost always takes it, so temporary's
                // "flac" is left for the loop to ask for in the rare case it is still wanted: review 6, P3.)
                if (is_sound(f) && !(flac_files && a.as_flac && a.as_flac->size() < f.size()))
                {
                    a.opened = wav_open(f, sound_effort);
                    a.open_tried = true;
                }
                a.done = true;
            });
        }
        // Sound inside an archive (9 November 2026, Edward: "chain archives to sound so that archives'
        // internal sound files can pass through this first"): a member of an archive made again from its
        // skeleton, or a file of one installed as its contents, taken as Sound as FLAC's mode takes a file.
        // exact_sound: a way of temporary's that gives f back byte for byte ("flac", "pmp") and what it
        // carries, where that comes out clearly under LZMA2's estimate of f as it is (over 8 MiB, scaled
        // from eight stretches of 512 KiB across it, as a WAV's is in the loop).
        // (kept by the bytes' SHA-256, so an archive's weighing and its members' adding code each once)
        std::unordered_map<std::string, std::optional<std::pair<std::string, std::vector<uint8_t>>>> exact_sound_kept;
        std::unordered_map<std::string, uint64_t> exact_sound_as_is; // (LZMA2's estimate of each as it is, by the same key)
        std::optional<std::pair<std::string, std::vector<uint8_t>>> none_sound; // (what a file not sound is: always empty)
        auto exact_sound_of = [&](const std::vector<uint8_t>& f) -> std::optional<std::pair<std::string, std::vector<uint8_t>>>& {
            std::optional<std::pair<std::string, std::vector<uint8_t>>>& none = none_sound;
            if (!sound_exact || f.size() < 64 || !(is_sound(f) || (instructions_on && is_mp3(f)))) return none;
            const std::string key = sha256_hex(f);
            if (auto it = exact_sound_kept.find(key); it != exact_sound_kept.end()) return it->second;
            auto& kept_one = exact_sound_kept[key];
            std::pair<std::string, std::vector<uint8_t>> x;
            if (is_sound(f))
            {
                const timings::Scope t("pack.flac.member");
                auto w = wav_open(f, sound_effort);
                if (!w) return kept_one;
                x = {std::move(w->recipe), std::move(w->inner)};
            }
            else
            {
                const timings::Scope t("pack.mp3.member");
                auto p = mp3_to_pmp(f);
                if (!p) return kept_one;
                x = {"pmp " + std::to_string(p->size()), std::move(*p)};
            }
            uint64_t as_is = f.size();
            if (f.size() > (size_t(8) << 20))
            {
                std::vector<uint8_t> sample;
                const size_t stretch = size_t(512) << 10;
                for (size_t k = 0; k < 8; ++k)
                {
                    const size_t at = (f.size() - stretch) / 7 * k;
                    sample.insert(sample.end(), f.begin() + std::ptrdiff_t(at), f.begin() + std::ptrdiff_t(at + stretch));
                }
                as_is = std::min<uint64_t>(as_is, uint64_t(double(estimate(sample)) * double(f.size()) / double(sample.size())));
            }
            else
                as_is = std::min<uint64_t>(as_is, estimate(f));
            exact_sound_as_is[key] = as_is;
            if (x.second.size() + 104 + as_is / 200 < as_is) kept_one = std::move(x);
            return kept_one;
        };
        // The same, taken: counted, its bytes moved out of the cache, not copied, and the entry let go
        // (a second member of the same bytes codes them again: review of 9 November 2026, a tar of
        // WAVs held every member's FLAC stream twice to the end of the step).
        auto exact_sound = [&](const std::vector<uint8_t>& f) -> std::optional<std::pair<std::string, std::vector<uint8_t>>> {
            auto& x = exact_sound_of(f);
            if (!x) return std::nullopt;
            if (x->first.rfind("pmp ", 0) == 0) ++mp3s_opened;
            else
            {
                ++wavs_opened;
                wav_bytes += f.size();
            }
            std::optional<std::pair<std::string, std::vector<uint8_t>>> out = std::move(x);
            exact_sound_kept.erase(sha256_hex(f));
            return out;
        };
        // Whether a name Sound as FLAC would give a file is free: not taken, and not one with any taken
        // name where case is ignored or on macOS (review of 9 November 2026: Song.wav beside song.flac
        // became Song.flac, which Windows and macOS refuse to install beside song.flac).
        auto name_free = [&](const std::string& name, const std::unordered_set<std::string>& also) {
            if (taken.count(name) || also.count(name)) return false;
            const std::unordered_set<std::string>* sets[] = {&taken, &also};
            for (const std::unordered_set<std::string>* set : sets)
                for (const std::string& t : *set)
                    if (t.size() + 8 >= name.size() && name.size() + 8 >= t.size() &&
                        (names_one_ignoring_case({t, name}) || names_one_on_macos({t, name})))
                        return false;
            return true;
        };
        // A file an archive installed as its contents holds: with permanent, installed as name.flac (a
        // FLAC re-coded) where that is smaller and the name is free (not taken, nor one of `names`, the
        // archive's own); else by a way of temporary's (exact_sound); else as it is. Its path as added.
        auto add_sound_or_file = [&](ManifestEntry fe, std::vector<uint8_t> f, const std::unordered_set<std::string>& names) -> std::string {
            const char* lossless = flac_files && !is_sound(f) ? lossless_sound_name(f) : "";
            if (flac_files && (is_sound(f) || is_flac(f) || *lossless))
            {
                std::string why;
                const bool recode = is_flac(f);
                std::optional<std::vector<uint8_t>> g = recode ? flac_recoded(f, sound_effort) : is_sound(f) ? sound_as_flac(f, sound_effort) : lossless_as_flac(f, sound_effort, &why);
                if (*lossless && !g && why == "needs ffmpeg") ++lossless_need_ffmpeg;
                const size_t slash = fe.path.find_last_of('/'), dot = fe.path.find_last_of('.');
                const std::string name = recode ? fe.path : (dot != std::string::npos && (slash == std::string::npos || dot > slash) ? fe.path.substr(0, dot) : fe.path) + ".flac";
                if (g && g->size() + (recode ? 64 + f.size() / 200 : 0) < f.size() && (recode || name_free(name, names)))
                {
                    (recode ? flacs_recoded : sounds_to_flac) += 1;
                    sound_flac_was += f.size();
                    sound_flac_now += g->size();
                    m.changed_on_packing.push_back(fe.path + (recode ? " (re-coded)" : " (as " + name + ")"));
                    taken.insert(name);
                    fe.path = name;
                    add_file(fe, std::move(*g), {});
                    return name;
                }
            }
            if (auto x = exact_sound(f))
            {
                fe.remake = std::move(x->first);
                add_file(fe, std::move(x->second), std::move(f));
                return fe.path;
            }
            add_file(fe, std::move(f), {});
            return fe.path;
        };
        for (ManifestEntry& e : m.entries)
        {
            if (e.dir)
            {
                entries.push_back(e); // listed already in dirs
                carried.emplace_back();
                kept.emplace_back();
                continue;
            }
            prepare_from(fi);
            const size_t this_file = fi;
            std::vector<uint8_t>& b = bytes[fi++];
            if (copy_of.count(e.path))
            {
                add_file(e, std::move(b), {}, e.sha256); // (a copy: carried as its first, below)
                continue;
            }
            // v31: what mixing makes of what it holds, timed on 1 MiB in 8 stretches evenly across it
            // (LZMA2's estimate understates what Sieve does with a folder of text: the source's 7z,
            // made by 7-Zip at its strongest, was left as it was by LZMA2's measure, though mixed
            // its files came to 23% less; 27 October 2026).
            auto mixed_estimate = [&](const std::vector<uint8_t>& inner) -> uint64_t {
                if (!members_on || prioritise_decoding() || inner.size() < (size_t(64) << 10)) return ~uint64_t(0);
                const size_t each = std::min<size_t>(inner.size(), size_t(1) << 20) / 8;
                std::vector<uint8_t> s;
                for (size_t k = 0; k < 8; ++k)
                {
                    const size_t at = (inner.size() - each) * k / 7;
                    s.insert(s.end(), inner.begin() + std::ptrdiff_t(at), inner.begin() + std::ptrdiff_t(at + each));
                }
                // Mixing's gain over LZMA2 on the sample, applied to LZMA2's estimate of the whole (a
                // sample alone misses what repeats across the whole, which LZMA2's dictionary finds).
                const double code = double(mix4_code(s, mix4_for(s.size())).size()), lz = double(std::max<uint64_t>(1, estimate(s)));
                return uint64_t(double(estimate(inner)) * std::min(1.0, code / lz));
            };
            // v33 draft: a text holding binary written as text (base64, hex, lists of byte values;
            // spans-v1, text_spans.hpp), carried as an archive made again from its skeleton is: its
            // entry the text with each span taken out ("spn <members> <skeleton size>"), each span
            // decoded after it as a member, "<file>/<n>", carried its own way. Each span checked to
            // give its characters back when written again; the whole checked to give the file back.
            // Where LZMA2's estimate of the skeleton and the members together comes out clearly
            // smaller than the file's. With or without an archives box (it always gives the file
            // back as it was), so first, where no box is ticked, and nothing else of this step.
            auto try_spans = [&]() -> bool {
                if (spans_on && b.size() >= 256)
                {
                    const timings::Scope t("pack.archives.spans");
                    // (Weighed ahead, on the threads, where it could be: prepare_from.)
                    std::optional<SpansAhead> ahead = this_file < ahead_to ? std::move(spans_ahead[this_file]) : weigh_spans(b);
                    spans_ahead[this_file].reset();
                    if (ahead)
                    {
                        std::vector<spans::Span>& found = ahead->found;
                        std::vector<uint8_t>& sk = ahead->sk;
                        std::vector<std::span<const uint8_t>> parts;
                        for (const spans::Span& x : found) parts.emplace_back(x.bytes);
                        for (auto& [sha, form] : ahead->brunsli) brunsli_kept.emplace(sha, std::move(form));
                        const uint64_t jpegs = ahead->jpegs, eb = ahead->eb, ej = ahead->ej;
                        const double rb = ahead->rb, rj = ahead->rj;
                        const uint64_t mb = rb < 0 ? ~uint64_t(0) : uint64_t(double(eb) * rb), mj = rj < 0 ? ~uint64_t(0) : uint64_t(double(ej) * rj);
                        const uint64_t whole = std::min(std::min<uint64_t>(b.size(), eb), mb);
                        const uint64_t apart = std::min(ej, mj) + jpegs + 8 * found.size();
                        if (apart + 64 + whole / 200 < whole && spans::made_from(sk, parts) == b)
                        {
                            progress(e.path + ", " + std::to_string(b.size()) + " bytes holding " + std::to_string(found.size()) + " span(s) of binary written as text: carried decoded (about " +
                                     std::to_string(apart) + " bytes packed, against " + std::to_string(whole) + ")");
                            ++spans_files;
                            ManifestEntry r = e;
                            r.remake = "spn " + std::to_string(found.size()) + " " + std::to_string(sk.size());
                            add_file(r, std::move(sk), std::move(b), e.sha256);
                            const size_t digits = std::to_string(found.size()).size();
                            for (size_t k = 0; k < found.size(); ++k)
                            {
                                std::string n = std::to_string(k + 1);
                                n.insert(0, digits - n.size(), '0');
                                ManifestEntry me;
                                me.path = e.path + "/" + n;
                                me.member = true;
                                spans_bytes += found[k].bytes.size();
                                add_file(me, std::move(found[k].bytes), {});
                            }
                            return true;
                        }
                    }
                }
                return false;
            };
            if (!optimise_archives && !sound_like(b))
            {
                if (!try_spans()) add_file(e, std::move(b), {}, e.sha256);
                continue;
            }
            // Only where it comes out clearly smaller: the archive as it is (packed, if that is smaller)
            // against what it holds, packed by LZMA2 or pulled tight by the rope (the search is
            // remembered, so packing it later does not search again), its names and recipe counted.
            // (v34: a WAV FLAC will code is weighed first on a sample, below, and its whole estimate
            // made only where that is a near thing: 34 of a 55 MB WAV's 38 s went to it, 8 November 2026.)
            const bool wav_first = (sound_exact && is_sound(b)) || (flac_files && is_flac(b));
            std::optional<uint64_t> as_is_kept;
            auto as_is_of = [&]() -> uint64_t {
                if (!as_is_kept)
                {
                    const timings::Scope t("pack.archives.as-is");
                    as_is_kept = std::min<uint64_t>(b.size(), estimate(b));
                }
                return *as_is_kept;
            };
            if (!wav_first) as_is_of();
            auto worth = [&](const std::vector<uint8_t>& inner, uint64_t extra, bool one_file = true) {
                if (archives_always) return true; // SIEVE_ARCHIVES_ALWAYS: every archive read, for testing the readers
                uint64_t cost = 0;
                {
                    const timings::Scope t("pack.worth.lzma2");
                    cost = estimate(inner);
                }
                // (Already clearly smaller by LZMA2's estimate: so it is, and neither mixing's estimate
                // nor the rope's search is needed to say so. 0.13.78: the rope's search on a PNG's
                // pixels, about 6 MB for a 1920 by 1080 screenshot, took 21 s of its 30, when Optimise
                // Search opens every PNG. The packing that follows still searches what it carries.)
                const uint64_t as_is = as_is_of();
                if (cost + extra + 64 + as_is / 200 < as_is) return true;
                {
                    const timings::Scope t("pack.worth.mixed");
                    cost = std::min(cost, mixed_estimate(inner));
                }
                if (one_file && rope_seconds >= 0 && inner.size() >= 512)
                {
                    const timings::Scope t("pack.worth.rope");
                    cost = std::min<uint64_t>(cost, uint64_t(rope_search(inner, rope_seconds, rope_newest).estimate));
                }
                // By a clear margin (64 bytes and 0.5%): the estimate is LZMA2 at preset 6, the stream
                // preset 9, and a near thing is not worth giving up the archive as it was.
                return cost + extra + 64 + as_is / 200 < as_is;
            };
            // A single-stream archive (xz, gzip): remade exactly where a recipe gives it back, else
            // carried as what it holds, under its name without the extension.
            // An archive's members become files of the install only where every system can write them as
            // they are: none a name Windows cannot hold (a dot or a space at its end, CON, a colon...),
            // and no two one name where case is ignored, or (macOS) in NFC and NFD. Else the installer
            // refuses the whole install on that system. (7 November 2026, from encode.su: a cab in Adobe
            // Reader 9.4.0's setup held "turnonnotificationinactrobat.", carried as its contents and
            // then not installable on Windows.) Such an archive is left as it is.
            // (`names`: its files and folders; `files`: its files alone, as the installer weighs them.)
            auto members_writable = [&](const std::vector<std::string>& names, const std::vector<std::string>& files) -> bool {
                std::optional<std::pair<std::string, std::string>> bad;
                std::string why;
                if ((bad = name_windows_cannot_hold(names))) why = bad->first + " is a name Windows cannot hold (" + bad->second + ")";
                else if ((bad = names_one_ignoring_case(files))) why = bad->first + " and " + bad->second + " are one name where case is ignored";
                else if ((bad = names_one_on_macos(files))) why = bad->first + " and " + bad->second + " are one name on macOS";
                if (why.empty()) return true;
                progress(e.path + ": not opened, left as it is: " + why);
                return false;
            };
            auto single = [&](const char* format, std::optional<std::vector<uint8_t>> inner, const std::string& recipe, const std::string& name,
                              uint64_t extra) {
                if (!inner || !worth(*inner, extra)) return false;
                if (!recipe.empty() && temporary_ok)
                {
                    ManifestEntry r = e;
                    r.remake = recipe;
                    add_file(r, std::move(*inner), std::move(b), e.sha256);
                    return true;
                }
                if (!permanent_ok || taken.count(name)) return false; // (temporary only: what Sieve cannot make again is left as it is)
                if (!members_writable({name}, {name})) return false;
                taken.insert(name);
                ManifestEntry c = e;
                c.path = name;
                c.sha256.clear();
                // (one archive located alone: what it holds is the root; sound in it as Sound as FLAC takes
                // it, and the archive listed as holding what is installed, its new name if renamed)
                const std::string as = add_sound_or_file(c, std::move(*inner), {});
                m.unpacked.push_back({format, e.path, as, e.size});
                if (one) m.root = as;
                return true;
            };
            // An archive of files (7z, zip): carried as its contents, in a folder named after it.
            auto contents = [&](const char* format, std::vector<sieve::install::InMemory> all, const char* ext) {
                if (!permanent_ok) return false; // (temporary only: an archive is made again or left as it is)
                const std::string folder = contents_name(e.path, ext);
                std::vector<uint8_t> joined;
                uint64_t names = 0;
                size_t nfiles = 0;
                for (const auto& in : all)
                {
                    joined.insert(joined.end(), in.bytes.begin(), in.bytes.end());
                    names += folder.size() + in.entry.path.size() + 12;
                    nfiles += !in.entry.dir;
                }
                // (The rope's estimate only for an archive of one file: for more, their bytes joined
                // are not what the rope would be given.)
                if (all.empty() || taken.count(folder)) return false;
                {
                    std::vector<std::string> paths, files_only;
                    for (const auto& in : all)
                    {
                        paths.push_back((one ? std::string() : folder + "/") + in.entry.path);
                        if (!in.entry.dir) files_only.push_back(paths.back());
                    }
                    if (!members_writable(paths, files_only)) return false;
                }
                if (!worth(joined, names, nfiles == 1)) return false;
                taken.insert(folder);
                m.unpacked.push_back({format, e.path, folder, e.size});
                const std::string prefix = one ? std::string() : folder + "/";
                if (!one) add_dirs(prefix);
                std::unordered_set<std::string> own;
                for (const auto& in : all) own.insert(prefix + in.entry.path);
                for (auto& in : all)
                {
                    const std::string path = prefix + in.entry.path;
                    add_dirs(path);
                    if (in.entry.dir)
                    {
                        add_dir(path + "/");
                        continue;
                    }
                    ManifestEntry fe;
                    fe.path = path;
                    add_sound_or_file(fe, std::move(in.bytes), own); // (sound in it as Sound as FLAC takes it)
                }
                if (one) m.root = folder; // one archive located alone: its contents' folder is the root
                return true;
            };
            // v31: an archive made again from its skeleton, what it holds carried as its own files: the
            // archive's entry carries the skeleton alone ("skm <members> <skeleton size>"), each file
            // follows it as "<archive>/<n>" (n from 1, as many digits as the last, so their order is the
            // archive's), each carried its own way. Only where the data after the skeleton is the
            // archive's files, one after another, as it lists them; else as one (v21's "sk").
            auto as_members = [&](const std::vector<uint8_t>& whole, size_t skeleton, const std::vector<sieve::install::InMemory>& all) {
                if (!members_on) return false;
                std::vector<std::pair<size_t, size_t>> parts;
                size_t at = skeleton;
                for (const auto& in : all)
                {
                    if (in.entry.dir || in.bytes.empty()) continue;
                    if (whole.size() - at < in.bytes.size() || !std::equal(in.bytes.begin(), in.bytes.end(), whole.begin() + std::ptrdiff_t(at))) return false;
                    parts.emplace_back(at, in.bytes.size());
                    at += in.bytes.size();
                }
                if (at != whole.size() || parts.size() < 2) return false;
                ManifestEntry r = e;
                r.remake = "skm " + std::to_string(parts.size()) + " " + std::to_string(skeleton);
                add_file(r, std::vector<uint8_t>(whole.begin(), whole.begin() + std::ptrdiff_t(skeleton)), std::move(b), e.sha256);
                const size_t digits = std::to_string(parts.size()).size();
                for (size_t k = 0; k < parts.size(); ++k)
                {
                    std::string n = std::to_string(k + 1);
                    n.insert(0, digits - n.size(), '0');
                    ManifestEntry me;
                    me.path = e.path + "/" + n;
                    me.member = true;
                    std::vector<uint8_t> mb(whole.begin() + std::ptrdiff_t(parts[k].first), whole.begin() + std::ptrdiff_t(parts[k].first + parts[k].second));
                    // (a member that is sound, by a way of temporary's that gives it back exactly: the
                    // archive is made again from it as it was)
                    if (auto x = exact_sound(mb))
                    {
                        me.remake = std::move(x->first);
                        add_file(me, std::move(x->second), std::move(mb));
                    }
                    else
                        add_file(me, std::move(mb), {});
                }
                return true;
            };
            // v32: with permanent, a PNG is never installed as
            // its rows alone, which no viewer opens. Permanent alone: the same picture re-saved at its
            // smallest ("pngr", every chunk but its pixels' as it was), where that is smaller than the
            // PNG; else made again exactly, as temporary would; else left as it is. Both boxes: made
            // again exactly first, else re-saved. Measured on twelve of the repository's PNGs, re-saved
            // smaller every time (NEXT-VERSION §4a, 4).
            if (pngr_on && permanent_ok && is_png(b))
            {
                auto exact = [&]() {
                    for (size_t mk = 0; mk < png_makers.size(); ++mk)
                        if (auto x = png_made_with(mk, b, e.sha256); x && worth(x->first, 40))
                        {
                            ManifestEntry r = e;
                            r.remake = std::move(x->second);
                            add_file(r, std::move(x->first), std::move(b), e.sha256);
                            return true;
                        }
                    return false;
                };
                auto resaved = [&]() {
                    auto rs = png_resave_kept(b, e.sha256);
                    if (!rs || rs->png.size() >= b.size() || !worth(rs->inner, 40)) return false;
                    ++pngs_resaved;
                    m.changed_on_packing.push_back(e.path);
                    png_bytes += b.size();
                    png_resaved_bytes += rs->png.size();
                    progress(e.path + ", a PNG of " + std::to_string(b.size()) + " bytes, installed re-saved at its smallest, " + std::to_string(rs->png.size()) +
                             " bytes, the same picture (" + rs->recipe + ")");
                    ManifestEntry r = e;
                    r.remake = rs->recipe;
                    add_file(r, std::move(rs->inner), std::move(rs->png));
                    return true;
                };
                bool made = false;
                if (temporary_ok) made = exact() || resaved();
                else made = resaved() || exact();
                if (made && entries.back().remake.rfind("pngr ", 0) != 0) png_made = true;
                if (!made) add_file(e, std::move(b), {}, e.sha256);
                continue;
            }
            // Sound as FLAC: installed as a .flac file of the same samples, where one can be made that
            // any player opens and is smaller than the file, under a name nothing else takes. (A
            // WavPack, Monkey's Audio, TTA or ALAC file too, decoded by ffmpeg: cli/lossless_sound.hpp.)
            const char* lossless = flac_files && !is_sound(b) ? lossless_sound_name(b) : "";
            if (flac_files && (is_sound(b) || *lossless))
            {
                std::optional<std::vector<uint8_t>> f;
                std::string why;
                if (sound_ahead[this_file].done)
                {
                    f = std::move(sound_ahead[this_file].as_flac);
                    why = sound_ahead[this_file].lossless_why;
                }
                else
                {
                    const timings::Scope t("pack.flac.file");
                    f = *lossless ? lossless_as_flac(b, sound_effort, &why) : sound_as_flac(b, sound_effort);
                }
                if (*lossless && !f && why == "needs ffmpeg")
                {
                    if (!lossless_need_ffmpeg++)
                        progress(e.path + ", " + lossless + ", left as it is: Sound as FLAC reads " + lossless + " through ffmpeg, and " + ffmpeg_missing() +
                                 " (set one in the hallway's Settings, or give --ffmpeg PATH)");
                }
                const size_t slash = e.path.find_last_of('/'), dot = e.path.find_last_of('.');
                const std::string name = (dot != std::string::npos && (slash == std::string::npos || dot > slash) ? e.path.substr(0, dot) : e.path) + ".flac";
                if (f && f->size() < b.size() && name_free(name, {}) && members_writable({name}, {name}))
                {
                    taken.insert(name);
                    ++sounds_to_flac;
                    sound_flac_was += b.size();
                    sound_flac_now += f->size();
                    m.changed_on_packing.push_back(e.path + " (as " + name + ")");
                    progress(e.path + ", " + (*lossless ? lossless : sound_name(b)) + " of " + std::to_string(b.size()) + " bytes, installed as " + name + ", " + std::to_string(f->size()) +
                             " bytes, the same samples");
                    ManifestEntry c = e;
                    c.path = name;
                    if (one) m.root = name;
                    add_file(c, std::move(*f), {});
                    continue;
                }
            }
            // Sound as FLAC: a FLAC file re-coded at the priority's effort, its tags kept, where that is
            // clearly smaller (64 bytes and 0.5%).
            if (flac_files && is_flac(b))
            {
                std::optional<std::vector<uint8_t>> f;
                if (sound_ahead[this_file].done) f = std::move(sound_ahead[this_file].recoded);
                else
                {
                    const timings::Scope t("pack.flac.recode");
                    f = flac_recoded(b, sound_effort);
                }
                if (f && f->size() + 64 + b.size() / 200 < b.size())
                {
                    ++flacs_recoded;
                    sound_flac_was += b.size();
                    sound_flac_now += f->size();
                    m.changed_on_packing.push_back(e.path + " (re-coded)");
                    progress(e.path + ", a FLAC of " + std::to_string(b.size()) + " bytes, installed re-coded, " + std::to_string(f->size()) + " bytes, the same samples");
                    add_file(e, std::move(*f), {});
                    continue;
                }
            }
            if (sound_exact && is_sound(b))
            {
                std::optional<WavOpened> w;
                if (sound_ahead[this_file].done && sound_ahead[this_file].open_tried) w = std::move(sound_ahead[this_file].opened);
                else
                {
                    const timings::Scope t("pack.flac.open");
                    w = wav_open(b, sound_effort);
                }
                // (FLAC's stream is already coded: where it alone is clearly under the WAV's estimate, no
                // estimate of it is asked for.)
                // Weighed first against LZMA2 on 4 MiB taken in eight stretches from across the WAV, scaled to
                // the whole: FLAC kept at once where it is under nine tenths of that; else the whole estimate.
                // (On WoWRevived's seven WAVs the sample made LZMA2 smaller than the whole did, 40,566,923
                // bytes against 47,404,971 for Music-Human/03: the safe side; FLAC came to 70% to 84% of it.)
                bool clear = false;
                if (w && b.size() > (size_t(8) << 20))
                {
                    const timings::Scope t("pack.flac.sample");
                    std::vector<uint8_t> sample;
                    const size_t stretch = size_t(512) << 10;
                    for (size_t k = 0; k < 8; ++k)
                    {
                        const size_t at = (b.size() - stretch) / 7 * k;
                        sample.insert(sample.end(), b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(at + stretch));
                    }
                    const double scaled = double(estimate(sample)) * double(b.size()) / double(sample.size());
                    clear = double(w->inner.size() + 40 + 64) < 0.9 * scaled;
                    progress(e.path + ": LZMA2 about " + std::to_string(uint64_t(scaled)) + " by its sample, FLAC " + std::to_string(w->inner.size()) +
                             (clear ? ": FLAC taken" : ": a near thing, LZMA2 weighed on the whole"));
                }
                if (w && (clear || w->inner.size() + 40 + 64 + as_is_of() / 200 < as_is_of() || worth(w->inner, 40)))
                {
                    ++wavs_opened;
                    wav_bytes += b.size();
                    ManifestEntry r = e;
                    r.remake = std::move(w->recipe);
                    progress(e.path + ", " + std::string(sound_name(b)) + " of " + std::to_string(b.size()) + " bytes, its samples coded by FLAC: " + std::to_string(w->inner.size()) + " bytes");
                    add_file(r, std::move(w->inner), std::move(b), e.sha256);
                    continue;
                }
            }
            if (gif_on && temporary_ok && is_gif(b))
            {
                std::optional<GifOpened> g;
                {
                    const timings::Scope t("pack.gif.open");
                    g = gif_open(b);
                }
                if (g && worth(g->inner, 40))
                {
                    ++gifs_opened;
                    gif_frames += g->frames;
                    ManifestEntry r = e;
                    r.remake = std::move(g->recipe);
                    add_file(r, std::move(g->inner), std::move(b), e.sha256);
                    continue;
                }
            }
            // v25: a PNG made again exactly from its skeleton: its IDATs' deflate by preflate, their CRCs
            // worked out again; what it holds (its rows, as PNG filters them) carried as any file is.
            if (png_on && is_png(b))
            {
                bool done = false;
                for (size_t mk = 0; mk < png_makers.size(); ++mk)
                    if (auto x = png_made_with(mk, b, e.sha256); x && single("png", std::move(x->first), x->second, contents_name(e.path, ".png"), 40))
                    {
                        done = true;
                        break;
                    }
                if (done)
                {
                    png_made = true;
                    continue;
                }
            }
            if (is_xz(b))
            {
                auto inner = xz_inner(b);
                const std::string recipe = inner ? xz_recipe(b, *inner) : std::string();
                if (single("xz", std::move(inner), recipe, contents_name(e.path, ".xz"), 40)) continue;
            }
            if (is_gzip(b))
            {
                size_t members = 0;
                auto inner = gzip_inner(b, &members);
                const std::string recipe = inner && gzip_remake && members == 1 ? gzip_recipe(b, *inner) : std::string();
                std::string name = contents_name(e.path, ".gz");
                if (e.path.size() > 4 && e.path.compare(e.path.size() - 4, 4, ".tgz") == 0) name = e.path.substr(0, e.path.size() - 4) + ".tar";
                // v21: else made again by preflate from its skeleton, where that gives it back.
                if (recipe.empty() && v21 && inner)
                    if (auto sk = gzip_skeleton(b))
                    {
                        size_t skeleton = 0;
                        std::vector<uint8_t> whole = sk->inner(skeleton);
                        const std::string r = "sk " + std::to_string(skeleton) + " " + std::to_string(whole.size());
                        if (deflate_skeleton_remake(whole, skeleton) == b && single("gz", std::move(whole), r, name, 40)) continue;
                    }
                if (single("gz", std::move(inner), recipe, name, 40 + 2 * gzip_header_size(b))) continue;
            }
            if (newer_archives && is_bz2(b))
            {
                size_t streams = 0;
                auto inner = bz2_inner(b, &streams);
                const std::string recipe = inner ? bz2_recipe(b, *inner, streams) : std::string();
                std::string name = contents_name(e.path, ".bz2");
                for (const char* t : {".tbz2", ".tbz"})
                    if (e.path.size() > std::strlen(t) && e.path.compare(e.path.size() - std::strlen(t), std::strlen(t), t) == 0)
                        name = e.path.substr(0, e.path.size() - std::strlen(t)) + ".tar";
                if (single("bz2", std::move(inner), recipe, name, 40)) continue;
            }
            if (newer_archives && is_zstd(b))
            {
                size_t frames = 0;
                auto inner = zstd_inner(b, &frames);
                const std::string recipe = inner ? zstd_recipe(b, *inner, frames) : std::string();
                std::string name = contents_name(e.path, ".zst");
                if (e.path.size() > 5 && e.path.compare(e.path.size() - 5, 5, ".tzst") == 0) name = e.path.substr(0, e.path.size() - 5) + ".tar";
                if (single("zst", std::move(inner), recipe, name, 48)) continue;
            }
            // v20's: lz4, brotli (a file named .br: brotli has no mark), lzma and lzip.
            auto ends = [&](const char* t) {
                const size_t n = std::strlen(t);
                return e.path.size() > n && e.path.compare(e.path.size() - n, n, t) == 0;
            };
            auto renamed = [&](const char* ext, const char* tar_ext) {
                if (tar_ext && ends(tar_ext)) return e.path.substr(0, e.path.size() - std::strlen(tar_ext)) + ".tar";
                return contents_name(e.path, ext);
            };
            if (v20 && is_lz4(b))
            {
                size_t frames = 0;
                auto inner = lz4_inner(b, &frames);
                const std::string recipe = inner ? lz4_recipe(b, *inner, frames) : std::string();
                if (single("lz4", std::move(inner), recipe, renamed(".lz4", ".tlz4"), 56)) continue;
            }
            if (v20 && ends(".br"))
            {
                auto inner = brotli_inner(b);
                const std::string recipe = inner ? brotli_recipe(b, *inner) : std::string();
                if (single("br", std::move(inner), recipe, renamed(".br", nullptr), 40)) continue;
            }
            if (v20 && ends(".lzma") && is_lzma_alone(b))
            {
                auto inner = liblzma_inner(b, false);
                const std::string recipe = inner ? lzma_recipe(b, *inner) : std::string();
                if (single("lzma", std::move(inner), recipe, renamed(".lzma", nullptr), 40)) continue;
            }
            if (v20 && is_lzip(b))
                if (single("lz", liblzma_inner(b, true), std::string(), renamed(".lz", ".tlz"), 40)) continue;
            // v21: a 7z made again exactly from its skeleton and the data it holds; else, as before, its contents.
            // (Its contents weighed first, as cheaply as that is done for them: where they would come out
            // no smaller, the search for the levels that make its blocks again is not worth starting.)
            bool sevenz_worth = false;
            std::vector<sieve::install::InMemory> held7z; // (its files, for v31's members)
            if (v21 && temporary_ok && sieve::install::is_7z(b))
            {
                try
                {
                    held7z = sieve::install::read_7z(b);
                    std::vector<uint8_t> joined;
                    for (const auto& in : held7z) joined.insert(joined.end(), in.bytes.begin(), in.bytes.end());
                    sevenz_worth = !joined.empty() && worth(joined, 40, false);
                }
                catch (const std::exception&)
                {
                    sevenz_worth = false;
                }
            }
            if (sevenz_worth)
                if (auto sk = sevenz_skeleton(b))
                {
                    size_t skeleton = 0;
                    std::vector<uint8_t> whole = sk->inner(skeleton);
                    const std::string r = "sk " + std::to_string(skeleton) + " " + std::to_string(whole.size());
                    if (deflate_skeleton_remake(whole, skeleton) == b)
                    {
                        if (as_members(whole, skeleton, held7z)) continue;
                        if (single("7z", std::move(whole), r, contents_name(e.path, ".7z"), 40)) continue;
                    }
                }
            // (Its contents are read only where permanent lets them be carried: under temporary alone,
            // contents() would refuse them, and the read is the whole archive decompressed. Read once:
            // the files v21 read above are used again.)
            if (permanent_ok && sieve::install::is_7z(b))
            {
                std::vector<sieve::install::InMemory> all = std::move(held7z);
                if (all.empty())
                    try
                    {
                        all = sieve::install::read_7z(b);
                    }
                    catch (const std::exception&)
                    {
                        all.clear();
                    }
                if (contents("7z", std::move(all), ".7z")) continue;
            }
            // v21: a zip made again exactly from its skeleton and the data it holds; else, as before, its contents.
            if (v21 && temporary_ok && b.size() >= 4 && b[0] == 'P' && b[1] == 'K' && b[2] == 3 && b[3] == 4)
                if (auto zk = [&]() -> std::optional<ZipAhead> {
                        // (made a batch ahead where it could be: prepare_from)
                        {
                            std::lock_guard<std::mutex> lock(png_ahead_mx);
                            if (auto it = zip_ahead.find(png_ahead_key(0, b)); it != zip_ahead.end())
                            {
                                std::optional<ZipAhead> z;
                                z.swap(it->second);
                                zip_ahead.erase(it);
                                return z;
                            }
                        }
                        auto sk = zip_skeleton(b);
                        if (!sk) return std::nullopt;
                        ZipAhead a;
                        a.whole = sk->inner(a.skeleton);
                        a.remakes = deflate_skeleton_remake(a.whole, a.skeleton) == b;
                        return a;
                    }())
                {
                    size_t skeleton = zk->skeleton;
                    std::vector<uint8_t> whole = std::move(zk->whole);
                    const std::string r = "sk " + std::to_string(skeleton) + " " + std::to_string(whole.size());
                    if (zk->remakes)
                    {
                        if (members_on)
                            if (auto held = zip_entries(b))
                            {
                                std::vector<uint8_t> data(whole.begin() + std::ptrdiff_t(skeleton), whole.end());
                                if (worth(data, 40, false) && as_members(whole, skeleton, *held)) continue;
                            }
                        if (single("zip", std::move(whole), r, contents_name(e.path, ".zip"), 40)) continue;
                    }
                }
            if (permanent_ok)
                if (auto all = zip_entries(b))
                    if (contents("zip", std::move(*all), ".zip")) continue;
            // v22: a RAR 5 made again by the machine's own rar, where it gives the archive back byte for
            // byte from its files with their times; carried as its contents, with the recipe. Else, as
            // before, its contents alone.
            if (v22 && rar_ok && b.size() >= 8 && std::memcmp(b.data(), "Rar!\x1A\x07\x01\x00", 8) == 0)
            {
                std::string why, version, how, switches;
                std::optional<std::filesystem::path> program;
                const auto hdr = rar::read_headers(b);
#ifdef _WIN32
                const int here = 0;
#else
                const int here = 1;
#endif
                std::string fmt;
                size_t links = 0;
                std::optional<std::vector<sieve::install::InMemory>> all;
                const std::string folder = contents_name(e.path, ".rar");
                if (!hdr) why = "its headers could not be read";
                else if (!hdr->refused.empty()) why = hdr->refused;
                else if (hdr->host != here) why = std::string("it was made on ") + (hdr->host == 0 ? "Windows" : "a Unix system") + ", and rar here would write another";
                else if (taken.count(folder)) why = folder + " is taken";
                else if (!(all = libarchive_entries(b, fmt, &links)) || links) why = "libarchive cannot read it whole";
                else
                {
                    std::set<std::string> held, listed;
                    for (const auto& in : *all) held.insert(in.entry.path);
                    for (const rar::Member& mb : hdr->members) listed.insert(mb.path);
                    std::vector<uint8_t> joined;
                    uint64_t names = 0;
                    for (const auto& in : *all)
                    {
                        joined.insert(joined.end(), in.bytes.begin(), in.bytes.end());
                        names += folder.size() + in.entry.path.size() + 40;
                    }
                    std::vector<std::string> paths, files_only;
                    for (const auto& in : *all)
                    {
                        paths.push_back(folder + "/" + in.entry.path);
                        if (!in.entry.dir) files_only.push_back(paths.back());
                    }
                    if (held != listed || held.size() != hdr->members.size()) why = "its headers and libarchive do not list the same files";
                    else if (!members_writable(paths, files_only)) why.clear(); // (said, and left as it is)
                    else if (!worth(joined, names, all->size() == 1)) why.clear(); // not worth it: its contents are not either
                    else if (!(program = rar::find_program())) why = "rar was not found (" + rar::looked() + ")";
                    else if ((version = rar::program_version(*program)).empty()) why = "the rar found gives no version";
                    else
                    {
                        // Its files written out with their times, and rar run on them, each way to try in turn.
                        std::random_device rd;
                        const fs::path tmp = fs::temp_directory_path() / ("sieve-rar-" + std::to_string(rd()) + std::to_string(rd()));
                        std::error_code ec;
                        try
                        {
                            fs::create_directories(tmp);
                            for (const auto& in : *all)
                            {
                                const fs::path p = tmp / fs::path(std::u8string(in.entry.path.begin(), in.entry.path.end()));
                                if (in.entry.dir) fs::create_directories(p);
                                else
                                {
                                    fs::create_directories(p.parent_path());
                                    std::ofstream f(p, std::ios::binary | std::ios::trunc);
                                    f.write(reinterpret_cast<const char*>(in.bytes.data()), std::streamsize(in.bytes.size()));
                                }
                            }
                            std::string t_why;
                            if (!rar::set_times(tmp, hdr->members, t_why)) why = t_why;
                            else
                            {
                                const bool any_dir = std::any_of(hdr->members.begin(), hdr->members.end(), [](const rar::Member& x) { return x.dir; });
                                std::vector<std::string> hows = any_dir ? std::vector<std::string>{"top"} : std::vector<std::string>{"list", "top"};
                                std::vector<std::string> tries{hdr->switches};
                                tries.insert(tries.end(), hdr->alternatives.begin(), hdr->alternatives.end());
                                const fs::path out = tmp.string() + ".rar";
                                size_t best = 0;
                                const bool trace = std::getenv("SIEVE_RAR_TRACE") != nullptr;
                                for (const std::string& h : hows)
                                {
                                    for (const std::string& sw : tries)
                                    {
                                        std::string said;
                                        const int st = rar::make(*program, tmp, hdr->members, h, sw, out, &said);
                                        std::vector<uint8_t> made;
                                        {
                                            std::ifstream f(out, std::ios::binary);
                                            if (f) made.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
                                        }
                                        size_t same = 0;
                                        while (same < made.size() && same < b.size() && made[same] == b[same]) ++same;
                                        best = std::max(best, same);
                                        if (trace)
                                            std::fprintf(stderr, "rar: %s %s, %s: exit %d, %zu bytes of %zu, the same for %zu\n", e.path.c_str(), h.c_str(), sw.c_str(), st,
                                                         made.size(), b.size(), same);
                                        if (st == 0 && made == b)
                                        {
                                            how = h;
                                            switches = sw;
                                            break;
                                        }
                                    }
                                    if (!how.empty()) break;
                                }
                                fs::remove(out, ec);
                                if (how.empty())
                                    why = version + " did not make it again byte for byte (at best the same for its first " + std::to_string(best) + " bytes of " +
                                          std::to_string(b.size()) + ")";
                            }
                        }
                        catch (const std::exception& ex)
                        {
                            why = ex.what();
                        }
                        fs::remove_all(tmp, ec);
                        fs::remove(fs::path(tmp.string() + ".rar"), ec); // (left where a try failed part way)
                    }
                }
                if (!how.empty())
                {
                    taken.insert(folder);
                    Manifest::UnpackedArchive u{"rar", e.path, folder, e.size};
                    u.program = "rar";
                    u.program_version = version;
                    u.sha256 = e.sha256;
                    u.how = how;
                    u.switches = switches;
                    u.members = hdr->members;
                    m.unpacked.push_back(std::move(u));
                    const std::string prefix = one ? std::string() : folder + "/";
                    if (!one) add_dirs(prefix);
                    for (auto& in : *all)
                    {
                        const std::string path = prefix + in.entry.path;
                        add_dirs(path);
                        if (in.entry.dir)
                        {
                            add_dir(path + "/");
                            continue;
                        }
                        ManifestEntry fe;
                        fe.path = path;
                        add_file(fe, std::move(in.bytes), {});
                    }
                    if (one) m.root = folder;
                    rar_said.push_back(e.path + ": made again by " + version + " (" + how + ", " + switches + "); carried as its contents, with that recipe");
                    continue;
                }
                if (!why.empty()) rar_said.push_back(e.path + ": not made again by rar: " + why);
            }
            // A tar apart, estimated as the packer will carry it: its skeleton, its programs together
            // through the x86 filter (the x86 stream) and its other files together (the lzma2 stream,
            // or mixed). Against it, the tar whole: LZMA2's estimate of it, or the same parts but its
            // programs without the filter (mixing's estimate of a whole tar is no guide: a tar of two
            // programs and three texts was estimated at 3,031,331 mixed, and came to 3,287,159 by
            // LZMA2). Kept apart only by a clear margin. (Of two programs and three texts: 3,287,222
            // bytes whole, 3,069,629 apart, taken. Of a program of 131 KB, links to it and two texts:
            // 158,975 whole, 159,563 apart, taken too: there mixing the whole tar did better than the
            // filter apart, which LZMA2's estimates cannot see; 0.37% given up. Of Silesia's mozilla, 525 files
            // whose programs are Alpha's, which the filter does not fit: 13,376,239 whole, kept whole;
            // forced apart, 13,794,627 with temporary and 13,781,869 with permanent.)
            auto tar_worth = [&](const TarSkeleton& t, const std::vector<uint8_t>& whole, size_t skeleton) {
                if (archives_always) return true;
                // (a member that is sound, at what Sound as FLAC's temporary would carry it as: FLAC's
                // stream or packMP3's form, coded once and kept for the adding)
                std::vector<uint8_t> programs, rest;
                uint64_t sounds = 0, sound_as_is = 0;
                for (const auto& in : t.members)
                {
                    if (const auto& x = exact_sound_of(in.bytes))
                    {
                        sounds += x->second.size();
                        // (its own estimate as it is, made by exact_sound_of: not the members joined again)
                        const auto it = exact_sound_as_is.find(sha256_hex(in.bytes));
                        sound_as_is += it == exact_sound_as_is.end() ? in.bytes.size() : it->second;
                        continue;
                    }
                    std::vector<uint8_t>& to = is_program(in.bytes) ? programs : rest;
                    to.insert(to.end(), in.bytes.begin(), in.bytes.end());
                }
                const uint64_t sk_est = estimate(std::vector<uint8_t>(whole.begin(), whole.begin() + std::ptrdiff_t(skeleton)));
                const uint64_t shared = sk_est + (rest.empty() ? 0 : std::min(estimate(rest), mixed_estimate(rest)));
                const uint64_t filtered = programs.empty() ? 0 : pack_stream(programs, dictionary_for(programs.size()), true, 6, false, true).size();
                const uint64_t unfiltered = programs.empty() ? 0 : estimate(programs);
                const uint64_t apart = shared + filtered + sounds + 16 * t.members.size();
                // (as one: the sound with the rest, as its bytes)
                const uint64_t as_one = std::min(as_is_of(), shared + unfiltered + sound_as_is);
                return apart + 64 + as_one / 200 < as_one;
            };
            // v34: a PDF, with temporary, as its skeleton and members (pdf_skeleton): where its
            // skeleton, what its deflate streams hold (LZMA2 or mixing), and its JPEGs (each as its
            // brunsli form, where brunsli gives it back, else as it is) come out clearly under the PDF
            // as it is. Checked to give the PDF back before it is kept.
            // v34: what a picture's pixels come to, `w` wide and `c` bytes a pixel (0 wide: LZMA2's
            // estimate alone): LZMA2's estimate, or mixing's as a picture of that shape where it is less
            // (on 8 stretches of whole rows, its gain over LZMA2 there applied to the whole, as
            // mixed_estimate), but not under Prioritise Decoding Speed, which mixes nothing.
            auto picture_estimate = [&](const std::vector<uint8_t>& px, uint32_t w, uint32_t c) -> uint64_t {
                uint64_t carried = estimate(px);
                if (w && c && !prioritise_decoding() && px.size() >= (size_t(64) << 10))
                {
                    const size_t row = size_t(w) * c, rows = std::max<size_t>(2, (size_t(128) << 10) / row);
                    std::vector<uint8_t> sample;
                    for (size_t k = 0; k < 8 && px.size() >= rows * row; ++k)
                    {
                        const size_t at = (px.size() / row - rows) * k / 7 * row;
                        sample.insert(sample.end(), px.begin() + std::ptrdiff_t(at), px.begin() + std::ptrdiff_t(at + rows * row));
                    }
                    if (!sample.empty())
                    {
                        const double code = double(mix4_code(sample, mix4_for(sample.size(), w, c)).size()), lz = double(std::max<uint64_t>(1, estimate(sample)));
                        carried = std::min(carried, uint64_t(double(carried) * std::min(1.0, code / lz)));
                    }
                }
                return carried;
            };
            // v34: an MP3, with temporary, as packMP3 codes it (mp3_glue.hpp), where that gives it
            // back exactly and comes out clearly under the MP3 as it is (64 bytes and 0.5%).
            if (sound_exact && instructions_on && is_mp3(b))
                if (auto pmp = [&] {
                        const timings::Scope tm("pack.mp3");
                        return mp3_to_pmp(b);
                    }())
                {
                    const uint64_t as_one = as_is_of();
                    if (archives_always || pmp->size() + 64 + as_one / 200 < as_one)
                    {
                        ++mp3s_opened;
                        ManifestEntry r = e;
                        r.remake = "pmp " + std::to_string(pmp->size());
                        add_file(r, std::move(*pmp), std::move(b), e.sha256);
                        continue;
                    }
                }
            // v34: a PCX, with temporary, as its pixels (planes interleaved) and its header
            // (pcx_rle.hpp), where they come out clearly under the PCX as it is.
            if (temporary_ok && instructions_on && is_pcx(b))
                if (auto o = pcx_open(b))
                {
                    const size_t pixels = o->inner.size() - o->skeleton;
                    const uint64_t apart = picture_estimate(std::vector<uint8_t>(o->inner.begin(), o->inner.begin() + std::ptrdiff_t(pixels)), o->width, o->planes) +
                                           o->skeleton;
                    const uint64_t as_one = as_is_of();
                    if (archives_always || apart + 64 + as_one / 200 < as_one)
                    {
                        ++pcxs_opened;
                        ManifestEntry r = e;
                        r.remake = o->recipe;
                        add_file(r, std::move(o->inner), std::move(b), e.sha256);
                        continue;
                    }
                }
            // v34: a TIFF whose strips are compressed (deflate, LZW, PackBits), with temporary, as
            // its skeleton and what its strips hold (tiff_skeleton): where LZMA2's estimate of that, or
            // mixing's of its pixels as a picture of its width (on 8 stretches of whole rows, as
            // mixed_estimate), comes out clearly under the TIFF as it is. Checked to give it back first.
            if (temporary_ok && instructions_on && is_tiff(b))
                if (auto t = [&] {
                        const timings::Scope ts("pack.tiff.open");
                        return tiff_skeleton(b);
                    }())
                {
                    size_t skeleton = 0;
                    std::vector<uint8_t> whole = t->sk.inner(skeleton);
                    const std::vector<uint8_t> px(whole.begin() + std::ptrdiff_t(skeleton), whole.end());
                    const uint64_t carried = picture_estimate(px, t->width, t->pixel);
                    const uint64_t apart = estimate(std::vector<uint8_t>(whole.begin(), whole.begin() + std::ptrdiff_t(skeleton))) + carried;
                    const uint64_t as_one = as_is_of();
                    if ((archives_always || apart + 64 + as_one / 200 < as_one) && deflate_skeleton_remake(whole, skeleton, true) == b)
                    {
                        ++tiffs_opened;
                        progress(e.path + ", a TIFF of " + std::to_string(b.size()) + " bytes, opened: " + std::to_string(t->opened) + " strip(s) holding " +
                                 std::to_string(t->held) + " bytes (about " + std::to_string(apart) + " bytes packed, against " + std::to_string(as_one) + ")");
                        if (t->width) tiff_shapes[e.path] = {t->width, t->pixel};
                        ManifestEntry r = e;
                        r.remake = "tiff " + std::to_string(skeleton) + " " + std::to_string(whole.size());
                        add_file(r, std::move(whole), std::move(b), e.sha256);
                        continue;
                    }
                }
            if (members_on && temporary_ok && instructions_on && is_pdf(b))
                if (auto pdf = [&] {
                        const timings::Scope t("pack.pdf.open");
                        return pdf_skeleton(b);
                    }())
                {
                    size_t skeleton = 0;
                    std::vector<uint8_t> whole = pdf->sk.inner(skeleton);
                    std::vector<uint8_t> opened;
                    uint64_t jpegs = 0;
                    // (Each JPEG's brunsli form kept by its SHA-256 for the JPEG step, which takes the PDF's
                    // members once it is opened, so none is coded twice: review 6, P4.)
                    std::vector<std::pair<std::string, std::vector<uint8_t>>> forms;
                    for (const auto& in : pdf->members)
                        if (in.bytes.size() >= 2 && in.bytes[0] == 0xFF && in.bytes[1] == 0xD8)
                        {
                            auto form = jpeg_to_brunsli(in.bytes);
                            const bool smaller = form && form->size() < in.bytes.size();
                            jpegs += smaller ? form->size() : in.bytes.size();
                            if (smaller && in.bytes.size() >= 1024 && is_jpeg(in.bytes)) forms.emplace_back(sha256_hex(in.bytes), std::move(*form));
                        }
                        else opened.insert(opened.end(), in.bytes.begin(), in.bytes.end());
                    const uint64_t apart = estimate(std::vector<uint8_t>(whole.begin(), whole.begin() + std::ptrdiff_t(skeleton))) +
                                           (opened.empty() ? 0 : std::min(estimate(opened), mixed_estimate(opened))) + jpegs + 16 * pdf->members.size();
                    const uint64_t as_one = as_is_of();
                    if ((archives_always || apart + 64 + as_one / 200 < as_one) && deflate_skeleton_remake(whole, skeleton) == b)
                    {
                        ++pdfs_opened;
                        progress(e.path + ", a PDF of " + std::to_string(b.size()) + " bytes, opened: " + std::to_string(pdf->members.size()) + " stream(s), " +
                                 std::to_string(pdf->deflated) + " bytes of deflate and " + std::to_string(pdf->jpeg_bytes) + " of JPEG (about " + std::to_string(apart) +
                                 " bytes packed, against " + std::to_string(as_one) + ")");
                        if (pdf->members.size() >= 2 ? as_members(whole, skeleton, pdf->members) : single("pdf", std::move(whole), "sk " + std::to_string(skeleton) + " " + std::to_string(whole.size()), e.path, 40))
                        {
                            for (auto& [sha, form] : forms) brunsli_kept.emplace(std::move(sha), std::move(form));
                            continue;
                        }
                    }
                }
            // A tar, with temporary: made again exactly from its skeleton, its files carried as its
            // members, each its own way (tar_skeleton), where that is smaller. Checked to give the tar
            // back before it is kept.
            if (members_on && temporary_ok && is_tar(b))
                if (auto t = tar_skeleton(b))
                {
                    size_t skeleton = 0;
                    std::vector<uint8_t> whole = t->sk.inner(skeleton);
                    if (tar_worth(*t, whole, skeleton) && deflate_skeleton_remake(whole, skeleton) == b && as_members(whole, skeleton, t->members)) continue;
                }
            if (v20 && permanent_ok)
            {
                std::string format;
                if (auto all = libarchive_entries(b, format))
                {
                    // Its folder: the name without its extension, whatever that is (.rar, .cab, .iso ...).
                    const size_t dot = e.path.find_last_of('.'), slash = e.path.find_last_of('/');
                    const std::string ext = dot != std::string::npos && (slash == std::string::npos || dot > slash) ? e.path.substr(dot) : std::string();
                    if (contents(format.c_str(), std::move(*all), ext.c_str())) continue;
                }
            }
            // A tar with permanent alone that was not taken as its files (one holding links, which its
            // files alone would lose, or where its files are not smaller): made again exactly from its
            // skeleton instead, as temporary would, where Sieve can.
            if (members_on && permanent_ok && !temporary_ok && is_tar(b))
                if (auto t = tar_skeleton(b))
                {
                    size_t skeleton = 0;
                    std::vector<uint8_t> whole = t->sk.inner(skeleton);
                    if (tar_worth(*t, whole, skeleton) && deflate_skeleton_remake(whole, skeleton) == b && as_members(whole, skeleton, t->members)) continue;
                }
            // v34: the zlib streams inside a file of any other kind (zlib_streams), with temporary:
            // carried as what they hold ("sk", v21) where that is clearly smaller (worth), checked to
            // give the file back first.
            if (temporary_ok && instructions_on && b.size() >= 1024)
                if (auto z = [&] {
                        const timings::Scope tz("pack.zlib.scan");
                        return zlib_streams(b);
                    }())
                {
                    size_t skeleton = 0;
                    std::vector<uint8_t> whole = z->sk.inner(skeleton);
                    if (worth(whole, 40) && deflate_skeleton_remake(whole, skeleton) == b)
                    {
                        ++zlib_opened;
                        progress(e.path + ": " + std::to_string(z->streams) + " zlib stream(s) inside it opened, holding " + std::to_string(z->held) + " bytes");
                        ManifestEntry r = e;
                        r.remake = "sk " + std::to_string(skeleton) + " " + std::to_string(whole.size());
                        add_file(r, std::move(whole), std::move(b), e.sha256);
                        continue;
                    }
                }
            if (try_spans()) continue;
            add_file(e, std::move(b), {}, e.sha256);
        }
        const bool remade = !m.unpacked.empty() || std::any_of(entries.begin(), entries.end(), [](const ManifestEntry& x) { return !x.remake.empty(); });
        // (Sound as FLAC changes entries too, a name and its bytes, with nothing remade: so taken back)
        if (remade || sounds_to_flac || flacs_recoded)
        {
          if (remade)
          {
            m.archives = true;
            m.remake_gz = std::any_of(entries.begin(), entries.end(), [](const ManifestEntry& x) { return x.remake.rfind("gz ", 0) == 0; });
            // v19: some bzip2 or zstd remade, or carried as its contents.
            m.more_archives = std::any_of(entries.begin(), entries.end(), [](const ManifestEntry& x) { return x.remake.rfind("bz2 ", 0) == 0 || x.remake.rfind("zst ", 0) == 0; }) ||
                              std::any_of(m.unpacked.begin(), m.unpacked.end(), [](const Manifest::UnpackedArchive& u) { return u.format == "bz2" || u.format == "zst"; });
            // v20: some lz4, brotli or lzma remade, or one of those or an lzip carried as its contents.
            m.v20 =
                std::any_of(entries.begin(), entries.end(),
                            [](const ManifestEntry& x) { return x.remake.rfind("lz4 ", 0) == 0 || x.remake.rfind("br ", 0) == 0 || x.remake.rfind("lzma ", 0) == 0; }) ||
                std::any_of(m.unpacked.begin(), m.unpacked.end(), [](const Manifest::UnpackedArchive& u) { return is_v20_format(u.format); });
            // v21: some gzip or zip made again by preflate.
            m.v21 = std::any_of(entries.begin(), entries.end(), [](const ManifestEntry& x) { return x.remake.rfind("sk ", 0) == 0; });
            // v22: some RAR to be made again by rar.
            m.v22 = std::any_of(m.unpacked.begin(), m.unpacked.end(), [](const Manifest::UnpackedArchive& u) { return !u.program.empty(); });
            m.v25 = png_made; // v25: some PNG made again from its skeleton
            if (m.v22) m.v21 = true; // v22 is v21 and more
            if (m.v21) m.v20 = true; // v21 is v20 and more
            if (m.v20) m.more_archives = true; // v20 is v19 and more
            if (m.more_archives) m.remake_gz = true; // v19 is v17 and more
          }
            // (A sound installed as .flac takes a new name, which may come before its neighbours' (tone.wav
            // as tone.flac, before tone.mp3): the listing put back in the order of names, as every
            // listing is, where one was renamed. 12 November 2026, found freezing v34: such a folder was
            // refused, "entries out of order". No other listing is reordered, so its bytes are as before.)
            std::vector<size_t> order(entries.size());
            for (size_t k = 0; k < order.size(); ++k) order[k] = k;
            if (sounds_to_flac)
                std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return entries[a].path < entries[b].path; });
            m.entries.clear();
            bytes.clear();
            original.clear();
            for (const size_t k : order)
            {
                m.entries.push_back(std::move(entries[k]));
                if (!m.entries.back().dir)
                {
                    bytes.push_back(std::move(carried[k]));
                    original.push_back(std::move(kept[k]));
                }
            }
            files.clear();
            for (ManifestEntry& e : m.entries)
                if (!e.dir) files.push_back(&e);
            m.files = files.size();
            m.bytes = 0;
            for (const ManifestEntry* f : files) m.bytes += f->size;
        }
        else
        {
            // Nothing changed: the bytes back where they were (the entries are the walk's still).
            bytes.clear();
            for (size_t k = 0; k < entries.size(); ++k)
                if (!entries[k].dir) bytes.push_back(std::move(carried[k]));
        }
    }

    // v32: a JPEG carried as its brunsli form ("jbr <form
    // size>"), made again on installing: brunsli recodes the JPEG's own coded values by a model made
    // for them. A compressed format, so under Compressed Formats' boxes, as a PNG is (Edward, 30
    // October 2026: "packed under all three methods"): with neither, carried as it is; temporary,
    // the JPEG made again byte for byte; permanent alone, the same coefficients with Huffman tables
    // made for them (Annex K, as `jpegtran -optimize`), so the same pixels in fewer bytes, made
    // again from its brunsli form, where that is smaller (else as temporary). Taken where brunsli
    // gives the file back byte for byte (checked here, before it is kept) and the form is smaller;
    // any other JPEG is carried as it is. Measured on ten original JPEGs, the form 15.25% to 21.91%
    // smaller; the tables −2.10% and −2.20% on Edward's phone photos.
    size_t jpegs_made = 0, jpegs_optimised = 0;
    uint64_t jpeg_bytes = 0, jpeg_forms = 0, jpeg_was = 0, jpeg_now = 0;
    if (jpeg_on && optimise_archives && m.compact && !stop_requested())
    {
        // Each JPEG on its own, on every core (the same result at any thread count), a stop heard at
        // each; then taken in the listing's order.
        // (v33 draft: a JPEG found written in a text too, a member of its text: the one kind of
        // member carried with a recipe of its own.)
        std::unordered_set<std::string> texts_with_spans;
        for (const ManifestEntry* f : files)
        {
            if (f->remake.rfind("spn ", 0) == 0) texts_with_spans.insert(f->path);
            // (v34: an archive's or a PDF's members as well, its JPEGs each as its brunsli form)
            if (instructions_on && f->remake.rfind("skm ", 0) == 0) texts_with_spans.insert(f->path);
        }
        auto in_spans = [&](const ManifestEntry& f) {
            const size_t slash = f.path.rfind('/');
            return slash != std::string::npos && texts_with_spans.count(f.path.substr(0, slash)) > 0;
        };
        std::vector<size_t> todo;
        for (size_t i = 0; i < files.size(); ++i)
            if (files[i]->remake.empty() && (!files[i]->member || in_spans(*files[i])) && bytes[i].size() >= 1024 && is_jpeg(bytes[i]) && !copy_of.count(files[i]->path))
                todo.push_back(i);
        struct Recoded
        {
            std::vector<uint8_t> form, better; // its brunsli form, and (permanent) the JPEG it installs as, where that is not the file
        };
        std::vector<std::optional<Recoded>> recoded(todo.size());
        const bool permanent_alone = !compressed_temporary();
        // (A JPEG with the same bytes as one before it, by their SHA-256, takes its recoding rather than
        // making it again: Edward, 2 November 2026, on folders with many copies of an asset. 100
        // copies of a 1.2 MB JPEG took 146 s, each recoded.)
        std::vector<int64_t> twin_of(todo.size(), -1);
        {
            // (By the listing's SHA-256: a JPEG here is not remade, so its bytes are the file's own.)
            std::unordered_map<std::string, size_t> first;
            for (size_t k = 0; k < todo.size(); ++k)
                if (const auto [it, fresh] = first.emplace(files[todo[k]]->sha256, k); !fresh) twin_of[k] = int64_t(it->second);
        }
        for_each_index(todo.size(), pack_threads(), [&](size_t k) {
            if (stop_requested() || twin_of[k] >= 0) return;
            const timings::Scope t("pack.jpeg");
            const std::vector<uint8_t>& b = bytes[todo[k]];
            if (permanent_alone)
                if (auto better = jpeg_optimised(b))
                    if (auto form = jpeg_to_brunsli(*better); form && form->size() < better->size())
                    {
                        recoded[k] = Recoded{std::move(*form), std::move(*better)};
                        return;
                    }
            if (const auto kept = brunsli_kept.find(files[todo[k]]->sha256); kept != brunsli_kept.end())
            {
                recoded[k] = Recoded{kept->second, {}}; // (made already, weighing its text's spans)
                return;
            }
            if (auto form = jpeg_to_brunsli(b); form && form->size() < b.size()) recoded[k] = Recoded{std::move(*form), {}};
        });
        for (size_t k = 0; k < todo.size(); ++k)
            if (twin_of[k] >= 0 && recoded[size_t(twin_of[k])]) recoded[k] = recoded[size_t(twin_of[k])];
        for (size_t k = 0; k < todo.size(); ++k)
        {
            if (!recoded[k]) continue;
            const size_t i = todo[k];
            Recoded& r = *recoded[k];
            if (original.size() != bytes.size()) original.resize(bytes.size());
            ++jpegs_made;
            jpeg_forms += r.form.size();
            files[i]->remake = "jbr " + std::to_string(r.form.size());
            if (!r.better.empty())
            {
                progress("file " + std::to_string(i + 1) + " of " + std::to_string(files.size()) + ": " + files[i]->path + ", a JPEG of " +
                         std::to_string(bytes[i].size()) + " bytes, installed with tables made for its values, " + std::to_string(r.better.size()) +
                         " bytes, the same picture, as its brunsli form of " + std::to_string(r.form.size()));
                ++jpegs_optimised;
                m.changed_on_packing.push_back(files[i]->path);
                jpeg_was += bytes[i].size();
                jpeg_now += r.better.size();
                jpeg_bytes += r.better.size();
                m.bytes = m.bytes - files[i]->size + r.better.size();
                files[i]->size = r.better.size();
                files[i]->sha256 = sha256_hex(r.better);
                original[i] = std::move(r.better);
            }
            else
            {
                progress("file " + std::to_string(i + 1) + " of " + std::to_string(files.size()) + ": " + files[i]->path + ", a JPEG of " +
                         std::to_string(bytes[i].size()) + " bytes, as its brunsli form of " + std::to_string(r.form.size()) + " (made again byte for byte)");
                jpeg_bytes += bytes[i].size();
                original[i] = std::move(bytes[i]);
            }
            bytes[i] = std::move(r.form);
        }
    }

    // A repeating byte or pattern (pattern_runs), seen first, before anything else looks at a file
    // (Edward, 2 November 2026: "the check likely needs to come before anything else"): such a file
    // is not looked for as an item of a line, a text made from another's lines or a delta of
    // another, each of which would go over all of it for nothing; the search below weighs it with no
    // search. (300 MB of zeros: looked at in under a second.)
    std::vector<char> patterned(files.size(), 0);
    for_each_index(files.size(), pack_threads(), [&](size_t i) { patterned[i] = !copy_of.count(files[i]->path) && pattern_runs(bytes[i]).has_value(); });
    // (Each copy's first, by its place in the listing now that archives may have added files.)
    std::unordered_map<std::string, size_t> file_index;
    if (!copy_of.empty())
        for (size_t i = 0; i < files.size(); ++i) file_index.emplace(files[i]->path, i);
    size_t copies_made = 0;
    uint64_t copies_bytes = 0;

    // Each file's way: an item of one of Sieve's lines, its place there (v5); a program in the x86
    // stream; a text made from another's lines, a mask; the rest as it is.
    std::vector<bool> item(files.size(), false);
    std::vector<size_t> used_lines;
    for (size_t i = 0; i < files.size(); ++i)
    {
        // (Not a copy of an item of Sieve's lines, whose size is listed as made, not as a number: a
        // reader checks a copy's size against its first's. Such a file is weighed as itself, an
        // item too where it is one. Found by CI step 10 at v33's freeze, 3 November 2026: the
        // hallway's degree sample holds MIDI items with the same bytes.)
        if (const auto c = copy_of.find(files[i]->path); c != copy_of.end())
            if (const auto k = file_index.find(c->second); k != file_index.end() && k->second < i && files[k->second]->way.rfind("item ", 0) != 0)
            {
                files[i]->way = "copy " + std::to_string(k->second);
                ++copies_made;
                copies_bytes += bytes[i].size();
                continue;
            }
        files[i]->way = !patterned[i] && is_program(bytes[i]) && files[i]->remake.empty() ? "x86" : "raw";
        if (patterned[i] || !items || bytes[i].empty() || !files[i]->remake.empty()) continue;
        if (const auto found = (*items)(bytes[i]))
        {
            // v6 carries an item only where its place is shorter than the file: the least of the two.
            if (m.minimal && m.line_widths.at(found->first) >= bytes[i].size()) continue;
            // Lines are numbered in the order the files first use them.
            auto slot = std::find(used_lines.begin(), used_lines.end(), found->first);
            if (slot == used_lines.end()) slot = used_lines.insert(used_lines.end(), found->first);
            files[i]->way = "item " + std::to_string(slot - used_lines.begin()) + " " + found->second;
            item[i] = true;
        }
    }
    // v7: each line's places coded where every one has a code and they come to less than raw, each
    // as it would be carried (as it is, or LZMA2 where that is smaller): near-identical models'
    // places pack to almost nothing raw, while their codes, numbers far apart, do not. A code's
    // length, as a varint, goes before it.
    std::vector<std::string> coding(m.lines.size()); // by the line's place in m.lines
    if (m.compact)
        for (size_t slot = 0; slot < used_lines.size(); ++slot)
        {
            const size_t line = used_lines[slot];
            if (!coder) continue;
            std::vector<uint8_t> raw, coded;
            bool all = true;
            std::vector<std::pair<size_t, std::vector<uint8_t>>> codes;
            for (size_t i = 0; i < files.size() && all; ++i)
                if (item[i] && item_line_of_way(files[i]->way) == slot)
                {
                    const std::string& w = files[i]->way;
                    const std::string place = w.substr(w.find(' ', 5) + 1);
                    auto c = (*coder)(line, place);
                    if (!c)
                    {
                        all = false;
                        continue;
                    }
                    const std::vector<uint8_t> p = place_bytes_of(place, m.line_widths.at(line));
                    raw.insert(raw.end(), p.begin(), p.end());
                    uint64_t n = c->size();
                    while (n >= 0x80)
                    {
                        coded.push_back(uint8_t(n | 0x80));
                        n >>= 7;
                    }
                    coded.push_back(uint8_t(n));
                    coded.insert(coded.end(), c->begin(), c->end());
                    codes.emplace_back(i, std::move(*c));
                }
            if (!all) continue;
            const uint64_t raw_carried = std::min<uint64_t>(raw.size(), estimate(raw));
            const uint64_t coded_carried = std::min<uint64_t>(coded.size(), estimate(coded));
            if (coded_carried >= raw_carried) continue;
            coding[line] = kCodedPlaces;
            static const char hx[] = "0123456789abcdef";
            for (auto& [i, c] : codes)
            {
                std::string h = "item " + std::to_string(slot) + " h";
                for (const uint8_t b : c) h += {hx[b >> 4], hx[b & 15]};
                files[i]->way = std::move(h);
            }
        }
    // v6: each line's items carried as places only where that is smaller, as it would be carried:
    // their places (raw, or LZMA2 where that is smaller) against their files packed together. Files
    // that are near one another (a sample of a line's places) pack to almost nothing as files and
    // stay files; a model alone is shorter as its digits. Measured at the quick preset the
    // derivations use, both alike.
    if (m.minimal)
        for (size_t slot = 0; slot < used_lines.size(); ++slot)
        {
            std::vector<uint8_t> as_files, as_places;
            for (size_t i = 0; i < files.size(); ++i)
                if (item[i] && item_line_of_way(files[i]->way) == slot)
                {
                    as_files.insert(as_files.end(), bytes[i].begin(), bytes[i].end());
                    const std::string& w = files[i]->way;
                    const std::string place = w.substr(w.find(' ', 5) + 1);
                    if (!coding[used_lines[slot]].empty())
                    {
                        // v7: a coded place, its length before it, as the items stream carries it.
                        std::vector<uint8_t> c;
                        for (size_t h = 1; h + 1 < place.size(); h += 2)
                            c.push_back(uint8_t(std::stoul(place.substr(h, 2), nullptr, 16)));
                        uint64_t n = c.size();
                        while (n >= 0x80)
                        {
                            as_places.push_back(uint8_t(n | 0x80));
                            n >>= 7;
                        }
                        as_places.push_back(uint8_t(n));
                        as_places.insert(as_places.end(), c.begin(), c.end());
                        continue;
                    }
                    const std::vector<uint8_t> p = place_bytes_of(place, m.line_widths.at(used_lines[slot]));
                    as_places.insert(as_places.end(), p.begin(), p.end());
                }
            const uint64_t places = std::min<uint64_t>(as_places.size(), estimate(as_places));
            if (places < estimate(as_files)) continue;
            for (size_t i = 0; i < files.size(); ++i)
                if (item[i] && item_line_of_way(files[i]->way) == slot)
                {
                    files[i]->way = is_program(bytes[i]) ? "x86" : "raw";
                    item[i] = false;
                }
        }
    // The lines some item still uses, numbered again in the order the files first use them.
    if (m.minimal)
    {
        std::vector<size_t> still;
        for (size_t i = 0; i < files.size(); ++i)
            if (item[i])
            {
                const size_t old = item_line_of_way(files[i]->way);
                auto at = std::find(still.begin(), still.end(), used_lines[old]);
                if (at == still.end()) at = still.insert(still.end(), used_lines[old]);
                const std::string& w = files[i]->way;
                files[i]->way = "item " + std::to_string(at - still.begin()) + w.substr(w.find(' ', 5));
            }
        used_lines = std::move(still);
    }
    std::vector<std::vector<std::string_view>> lines(files.size());
    std::vector<bool> text(files.size(), false);
    for (size_t i = 0; i < files.size(); ++i)
        if (files[i]->way == "raw" && files[i]->remake.empty() && !patterned[i] && std::find(bytes[i].begin(), bytes[i].end(), uint8_t('\n')) != bytes[i].end())
        {
            text[i] = true;
            lines[i] = lines_of(bytes[i]);
        }
    std::vector<size_t> order(files.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return bytes[a].size() > bytes[b].size(); }); // largest first
    std::vector<bool> base_of_some(files.size(), false), derived(files.size(), false);
    std::vector<std::vector<uint8_t>> masks(files.size());
    std::vector<size_t> base(files.size(), 0);
    std::unordered_map<size_t, std::unordered_set<std::string_view>> line_sets; // a base's lines, for a quick refusal
    for (const size_t t : order)
    {
        if (!text[t] || base_of_some[t]) continue;
        std::optional<std::vector<uint8_t>> best;
        size_t best_base = 0;
        for (const size_t b : order)
        {
            if (b == t || !text[b] || derived[b] || lines[b].size() < lines[t].size()) continue;
            if (best && (lines[b].size() + 7) / 8 >= best->size()) continue; // a smaller mask is had already
            auto [it, made] = line_sets.try_emplace(b);
            if (made) it->second.insert(lines[b].begin(), lines[b].end());
            bool all = true;
            for (const auto& l : lines[t])
                if (!it->second.count(l))
                {
                    all = false;
                    break;
                }
            if (!all) continue;
            if (auto mk = mask_of(lines[t], lines[b]))
            {
                best = std::move(mk);
                best_base = b;
            }
        }
        // Only where the mask packs smaller than the text itself. (Copies of a file ask for the same two
        // estimates, the file and a mask of all its lines: estimate keeps them, so 100 copies cost two.)
        if (best && estimate(*best) < estimate(bytes[t]))
        {
            derived[t] = true;
            base_of_some[best_base] = true;
            masks[t] = std::move(*best);
            base[t] = best_base;
            files[t]->way = "lines " + std::to_string(best_base);
        }
    }

    // v32: a file carried as its differences from another
    // file of the folder (delta-v1). Every file over 8 MiB carried as it is is cut into blocks
    // where its content says, one fingerprint a block; a file whose blocks are mostly another's is
    // written as copies from it and new bytes, where the copies cover at least half of it (the new
    // bytes then go in the lzma2 stream as any file's do, so the rest of the file is packed as well
    // as before, and the copies cost a few bytes each). Measured on a 160 MB pair (IDEAS §19.106):
    // under 1 MB of fingerprints, the base's index about 92 MB, built only for a pair found alike.
    // Decided before the search, so a file carried so is not searched: on a game's two maps of 160
    // MB each, hours of it. A file made from another is never a base, so nothing is made from a file
    // not yet made; its base is any file carried as itself.
    std::vector<std::vector<uint8_t>> delta_scripts(files.size());
    std::vector<bool> is_delta(files.size(), false);
    size_t delta_count = 0;
    uint64_t delta_bytes = 0, delta_script_bytes = 0;
    if (delta_on && !stop_requested())
    {
        const timings::Scope t("pack.delta");
        // Only files over 8 MiB: below that, the groups mixed together (v30) and LZMA2's window find
        // what files share, and better (two 100 KB texts sharing two thirds: as a delta 142,005 bytes,
        // mixed as a group 136,939). Above it a file is in no group, and two files further apart
        // than LZMA2's 64 MiB window share nothing in it (a 30 MB pair: 30,914,001 bytes with a
        // 16 MiB dictionary, 16,605,654 with 64 MiB; IDEAS §19.106). SIEVE_DELTA_FROM=N, for
        // testing, takes files of N bytes or more instead.
        uint64_t kSmallest = (uint64_t(8) << 20) + 1;
        if (const char* from = std::getenv("SIEVE_DELTA_FROM"))
            if (*from) kSmallest = std::max<uint64_t>(4096, std::strtoull(from, nullptr, 10));
        auto can_be = [&](size_t i) {
            const std::string& w = files[i]->way;
            return (w == "raw" || w == "x86") && files[i]->remake.empty() && !files[i]->member && !derived[i] && !patterned[i] && bytes[i].size() >= kSmallest &&
                   bytes[i].size() < (uint64_t(1) << 32);
        };
        std::vector<std::vector<delta::Block>> prints(files.size());
        std::unordered_map<uint64_t, std::vector<uint32_t>> owners; // a fingerprint's files (at most 16: a block every file has tells nothing)
        size_t candidates = 0;
        for (size_t i = 0; i < files.size(); ++i)
            if (can_be(i)) ++candidates;
        if (candidates >= 2)
        {
            progress("files alike: their blocks' fingerprints");
            for (size_t i = 0; i < files.size(); ++i)
            {
                if (!can_be(i)) continue;
                prints[i] = delta::blocks_of(bytes[i]);
                for (const delta::Block& b : prints[i])
                {
                    std::vector<uint32_t>& o = owners[b.print];
                    if (o.size() <= 16 && (o.empty() || o.back() != uint32_t(i))) o.push_back(uint32_t(i));
                }
            }
            std::vector<bool> is_base(files.size(), false);
            for (size_t i = 0; i < files.size() && !stop_requested(); ++i)
            {
                // (A program stays in the x86 stream; a file another's lines are drawn from stays itself,
                // since masks are applied before deltas.)
                if (prints[i].empty() || is_base[i] || base_of_some[i] || files[i]->way != "raw") continue;
                // The file whose blocks cover most of this one's bytes.
                std::unordered_map<uint32_t, uint64_t> shared;
                for (const delta::Block& b : prints[i])
                    if (auto it = owners.find(b.print); it != owners.end() && it->second.size() <= 16)
                        for (const uint32_t k : it->second)
                            if (k != i && !is_delta[k]) shared[k] += b.length;
                uint32_t best = 0;
                uint64_t most = 0;
                for (const auto& [k, n] : shared)
                    if (n > most || (n == most && k < best)) best = k, most = n;
                if (most * 2 < bytes[i].size()) continue;
                delta::Script sc = delta::make(bytes[best], bytes[i]);
                if (sc.copied * 2 < bytes[i].size()) continue;
                progress("file " + std::to_string(i + 1) + " of " + std::to_string(files.size()) + ": " + files[i]->path + ", " + std::to_string(bytes[i].size()) +
                         " bytes: as its differences from " + files[best]->path + ": " + std::to_string(sc.copies) + " copies covering " + std::to_string(sc.copied) +
                         " bytes, " + std::to_string(sc.fresh) + " new bytes, a script of " + std::to_string(sc.bytes.size()) + " bytes in the lzma2 stream");
                files[i]->way = "delta " + std::to_string(best) + " " + std::to_string(sc.bytes.size());
                delta_scripts[i] = std::move(sc.bytes);
                is_delta[i] = true;
                is_base[best] = true;
                ++delta_count;
                delta_bytes += bytes[i].size();
                delta_script_bytes += delta_scripts[i].size();
            }
        }
    }

    // v8: a file carried by the tightened rope (rope-wave-v1) where its code, searched for within the
    // time given, is smaller than the file packed alone. Not a file with a copy in the folder: the
    // LZMA2 stream carries a copy for almost nothing, a rope code each time; nor a small one.
    std::vector<std::vector<uint8_t>> rope_codes(files.size());
    std::vector<RopeParams> rope_params(files.size());
    std::vector<std::vector<uint8_t>> piece_z(files.size()); // v13: a file's LZMA2 pieces, joined
    PackReport r;
    r.deltas = delta_count;
    r.copies = copies_made;
    r.copy_bytes = copies_bytes;
    r.spans = spans_files;
    r.span_bytes = spans_bytes;
    r.jpegs = jpegs_made;
    r.jpeg_bytes = jpeg_bytes;
    r.jpeg_forms = jpeg_forms;
    r.jpegs_optimised = jpegs_optimised;
    r.jpeg_was = jpeg_was;
    r.jpeg_now = jpeg_now;
    r.pngs_resaved = pngs_resaved;
    r.gifs_opened = gifs_opened;
    r.wavs_opened = wavs_opened;
    r.sounds_to_flac = sounds_to_flac;
    r.lossless_need_ffmpeg = lossless_need_ffmpeg;
    r.flacs_recoded = flacs_recoded;
    r.pdfs_opened = pdfs_opened;
    r.tiffs_opened = tiffs_opened;
    r.zlib_opened = zlib_opened;
    r.pcxs_opened = pcxs_opened;
    r.mp3s_opened = mp3s_opened;
    r.sound_flac_was = sound_flac_was;
    r.sound_flac_now = sound_flac_now;
    r.wav_bytes = wav_bytes;
    r.gif_frames = gif_frames;
    r.png_bytes = png_bytes;
    r.png_resaved_bytes = png_resaved_bytes;
    r.delta_bytes = delta_bytes;
    r.delta_scripts = delta_script_bytes;
    m.roped = m.rope_columns = m.rope_lines = m.rope_groups = m.pieces = m.rope_above = false;
    bool rope_triangle = false; // v23: some rope way rope-wave-v6's
    bool mixed = false;         // v24: some file carried by mixing
    bool mixed2 = false;        // v26: some file carried by mix-v2
    bool mixed3 = false;        // v27: some file carried by mix-v3
    bool mixed4 = false;        // v28: some file carried by mix-v4
    if (m.compact && rope_seconds >= 0)
    {
        // Each file's bytes' SHA-256, for the copies here and mixing's note below: the listing's, where
        // the bytes carried are the file's own (not remade); else worked out (on every core).
        std::vector<std::string> sha(files.size());
        for_each_index(files.size(), pack_threads(), [&](size_t i) {
            const bool own = files[i]->remake.empty() && (i >= original.size() || original[i].empty()) && files[i]->sha256.size() == 64;
            sha[i] = own ? files[i]->sha256 : sha256_hex(bytes[i]);
        });
        std::unordered_map<std::string, size_t> copies;
        for (size_t i = 0; i < files.size(); ++i) ++copies[sha[i]];
        // v33 draft (2 November 2026): a program too (the x86 stream's), to be weighed mixed whole,
        // through the x86 filter, against the stream: 16 programs of 98 KB to 11.8 MB (Linux's and
        // Windows', x86 and x86-64) mixed so 3.0% to 15.1% under LZMA2 with the filter, every one
        // (results/programs-mixed-2026-11-02.md). Not where decoding speed is chosen.
        // (Where mixing would be tried: 4 KiB to 16 MiB, or any size with Try every way or Optimise
        // Search, which turns it on over 16 MiB.)
        const bool programs_mixed = match_ways_on && !prioritise_decoding();
        auto program_mixed = [&](size_t i) {
            return programs_mixed && files[i]->way == "x86" && bytes[i].size() >= 4096 &&
                   (bytes[i].size() <= (size_t(16) << 20) || rope_search_every_wave() || optimise_search());
        };
        std::vector<size_t> todo;
        for (size_t i = 0; i < files.size(); ++i)
            if ((files[i]->way == "raw" || program_mixed(i)) && bytes[i].size() >= 512 && copies[sha[i]] == 1 && files[i]->remake.rfind("jbr ", 0) != 0)
                todo.push_back(i); // (a JPEG's brunsli form is coded already: nothing to search for)
        // Every file not searched, and why, said once for it as the searched ones are below (Keep a
        // log keeps it): nothing a file was or was not tried for goes unsaid.
        {
            size_t at = 0;
            for (size_t i = 0; i < files.size(); ++i)
            {
                if (at < todo.size() && todo[at] == i)
                {
                    ++at;
                    continue;
                }
                const std::string& w = files[i]->way;
                std::string why;
                if ((w == "raw" || w == "x86") && files[i]->remake.rfind("jbr ", 0) == 0) why = "a JPEG carried as its brunsli form (above), coded already";
                else if (w == "raw" || w == "x86")
                    why = bytes[i].size() < 512 ? "under 512 bytes"
                          : copies[sha[i]] > 1 ? "a copy of another file here, which the lzma2 stream carries for almost nothing"
                                                             : "carried as it is";
                if (w == "x86") why += "; a program, through the x86 filter";
                if (w.rfind("item ", 0) == 0) why = "an item of Sieve's lines, carried as its place on the line";
                if (w.rfind("lines ", 0) == 0) why = "made from another file's lines (" + files[std::stoul(w.substr(6))]->path + "), carried as a mask of them";
                if (w.rfind("delta ", 0) == 0) why = "carried as its differences from " + files[std::stoul(w.substr(6))]->path + " (above)";
                if (why.empty()) why = "carried as " + w;
                progress("file " + std::to_string(i + 1) + " of " + std::to_string(files.size()) + ": " + files[i]->path + ", " + std::to_string(bytes[i].size()) +
                         " bytes: not searched (" + why + ")" + (w == "raw" || w == "x86" ? "; in the lzma2 stream" : ""));
            }
        }
        // Each file's way found on its own (IDEAS §19.99), several files at once: as many as the
        // threads, and no more than half the memory free holds a mixer each (its tables, as the
        // groups' below); each file's own work (cutting, LZMA2's passes) takes its share of the
        // threads, so a search with a time limit has a core of its own as it had alone. What each
        // finds is kept by file and taken below in the listing's order, as one thread takes it, so
        // the instructions are the same at any count (but where a search's time limit cuts it short).
        struct Found
        {
            bool done = false;
            size_t tried = 0;
            bool decoding_first = false;
            std::string way;
            std::vector<uint8_t> code;
            RopeParams params;
        };
        std::vector<Found> found(files.size());
        // (Each worker's memory: a mixer, or for the largest file its LZMA2 estimate, about twelve
        // times its dictionary, beside the file's rope code and pieces, about three times its size;
        // whichever is more, so a folder of large files is not given a worker per core.)
        uint64_t largest = 0;
        for (const size_t i : todo) largest = std::max<uint64_t>(largest, bytes[i].size());
        const uint64_t free_now = memory_free(), mixer = (uint64_t(16) << 22) * 4 + (uint64_t(48) << 20);
        const uint64_t each = std::max<uint64_t>(mixer, uint64_t(dictionary_for(largest)) * 12 + (uint64_t(16) << 20) + largest * 3);
        const unsigned workers = unsigned(std::clamp<uint64_t>(std::min<uint64_t>(todo.size(), free_now ? free_now / 2 / each : 2), 1, pack_threads()));
        const unsigned share = workers > 1 ? std::max(1u, pack_threads() / workers) : 0;
        // (One file, carried as it is, its estimate made as the stream's first pass and kept: whole_estimate.)
        g_keep_first = files.size() == 1 && todo.size() == 1 && files[0]->way == "raw";
        for_each_index(todo.size(), workers, [&](size_t k) {
            const size_t i = todo[k];
            const InnerThreads inner(share);
            if (stop_requested()) return; // asked to stop: the rest carried as they are, by LZMA2
            Found& got = found[i];
            // Optimise Search (2 November 2026, Edward): Try every way chosen for this file by its
            // kind, from what was measured, in place of the box.
            bool every_here = rope_search_every_wave();
            if (optimise_search())
            {
                auto [on, why] = optimised_every_way(bytes[i]);
                // (A file over 16 MiB that LZMA2 cannot shrink, by its samples (flat_samples): Try every
                // way mixes it whole only to have the rising bar refuse it, unless mixing does far better
                // than LZMA2 on it. Its three samples mixed, each its best of mixing's three trials; where
                // mixing's lead over LZMA2 on them, together, is under half the bar for the file, it is
                // left as without Optimise Search. The FLAC of 52 MB: a lead of 0.38% on its samples and
                // 0.43% whole, against a bar of 1.26%; mixed whole, 229 s of its 428, then refused, with
                // 171 s of the rope's search for nothing more. 7 November 2026.)
                std::string why_text = why;
                if (on && mix_on && mix4_on && match_ways_on && files[i]->way == "raw" && bytes[i].size() > (size_t(16) << 20) && !stop_requested() &&
                    !(bytes[i].size() >= 3 && bytes[i][0] == 0xFF && bytes[i][1] == 0xD8 && bytes[i][2] == 0xFF))
                    if (const auto flat = flat_samples(bytes[i]))
                    {
                        constexpr size_t kSample = size_t(1) << 20;
                        const size_t n = bytes[i].size();
                        const size_t at[3] = {0, n / 2 - kSample / 2, n - kSample};
                        Mix4Params trial[3];
                        trial[0] = trial[1] = trial[2] = mix4_for(kSample);
                        trial[1].candidates = trial[2].candidates = 2;
                        trial[2].recover = true, trial[2].min_match = 4;
                        uint64_t mixed[9] = {};
                        for_each_index(9, share ? share : pack_threads(), [&](size_t k) {
                            const std::span<const uint8_t> s(bytes[i].data() + at[k / 3], kSample);
                            mixed[k] = mix4_code(s, trial[k % 3], nullptr).size();
                        });
                        int64_t lead = 0;
                        for (int k = 0; k < 3; ++k)
                            lead += int64_t((*flat)[size_t(k)]) - int64_t(std::min({mixed[3 * k], mixed[3 * k + 1], mixed[3 * k + 2]}));
                        const double lead_share = double(lead) / double(3 * kSample);
                        const double bar = 0.01 + 0.005 * double(n) / 1e8;
                        if (!stop_requested() && lead_share * 2 < bar)
                        {
                            on = false;
                            char t[256];
                            std::snprintf(t, sizeof t,
                                          "over 16 MiB, and LZMA2 cannot shrink it: mixing %.2f%% under LZMA2 on its three samples, under half the bar of %.2f%% "
                                          "it would have to clear",
                                          100.0 * lead_share, 100.0 * bar);
                            why_text = t;
                        }
                    }
                every_here = on;
                progress("file " + std::to_string(i + 1) + " of " + std::to_string(files.size()) + ": " + files[i]->path + ", Optimise Search: Try every way " +
                         (on ? "on" : "off") + " (" + why_text + ")");
            }
            const EveryWaveHere every_wave_here(every_here);
            // (A program, v33 draft: against LZMA2 with the x86 filter, as the x86 stream carries it,
            // and mixing whole through the filter; not the rope or pieces, which its bytes do not suit.)
            const bool program = files[i]->way == "x86";
            FileWays fw;
            // (A program's LZMA2 figure is first read when its mixing is weighed against it, so it is
            // made on a thread of its own while the program is mixed, and waited for there; where it
            // is not mixed, at once. 6 November 2026: an 11 MB program's 5 s of it had come first.)
            std::shared_future<uint64_t> figure_later;
            // (Waited for on every way out, a force stop or an exception included: its task reads this
            // file's bytes, which go when the packing does, and a copy of its future kept by the ways'
            // cache would not wait for it. The review of 6 November 2026.)
            struct WaitForFigure
            {
                std::shared_future<uint64_t>& f;
                ~WaitForFigure()
                {
                    if (f.valid()) f.wait();
                }
            } wait_for_figure{figure_later};
            const bool program_mixed = program && mix_on && !prioritise_decoding() && !stop_requested() &&
                                       (rope_search_every_wave() || bytes[i].size() <= (size_t(16) << 20));
            if (program && program_mixed)
            {
                const std::atomic<int>* stop = current_stop();
                const std::vector<uint8_t>* b = &bytes[i];
                figure_later = std::async(std::launch::async, [stop, b] {
                                    const StopScope scope(stop, nullptr);
                                    return uint64_t(pack_stream(*b, dictionary_for(b->size()), true, 6, false, true).size());
                                }).share();
                fw.rope_bytes = UINT64_MAX;
            }
            else if (program)
                fw.lzma2 = pack_stream(bytes[i], dictionary_for(bytes[i].size()), true, 6, false, true).size(), fw.rope_bytes = UINT64_MAX;
            else
            {
                progress("file " + std::to_string(i + 1) + " of " + std::to_string(files.size()) + ": " + files[i]->path + ", the rope and pieces");
                // The smallest of LZMA2 alone, the rope, and (v13) the file in pieces (file_ways).
                fw = file_ways(bytes[i], rope_seconds, rope_newest, pieces);
                // (a file the rope was not searched for: its LZMA2 figure still being made, beside
                // the mixing below, and taken as a program's is; IDEAS 19.120 (a))
                if (fw.lzma2_later.valid()) figure_later = std::move(fw.lzma2_later), fw.lzma2_later = {};
            }
            got.tried = fw.tried;
            if (fw.forced || force_requested()) return; // force stop: this file and the rest as they are
            std::string way;
            std::vector<uint8_t> code;
            RopeParams params;
            uint64_t best = fw.lzma2;
            // (a figure still being made, a program's or one the rope's probe left: waited for where it
            // is first needed, before mixing is weighed against it)
            auto take_figure = [&] {
                if (!figure_later.valid()) return;
                fw.lzma2 = figure_later.get();
                if (way.empty()) best = fw.lzma2;
            };
            if (fw.rope_bytes < best)
            {
                best = fw.rope_bytes;
                way = "rope " + fw.rope.text();
                code = std::move(fw.rope_code);
                params = fw.rope;
            }
            // v33 draft: runs of one byte, each its length and byte (Edward: "squashed down to length x
            // 00 using a repeating character counter"), where that is the smallest.
            if (runs_way_on && !fw.runs_code.empty())
            {
                uint64_t n = fw.runs_code.size(), vl = 1;
                while (n >>= 7) ++vl;
                if (fw.runs_code.size() + vl < best)
                {
                    best = fw.runs_code.size() + vl;
                    way = "runs";
                    code = fw.runs_code;
                    params = RopeParams{};
                }
            }
            if (fw.has_pieces && fw.pieces_bytes < best)
            {
                best = fw.pieces_bytes;
                way = fw.pieces_way;
                code = std::move(fw.pieces_code);
                params = fw.pieces_rope;
                piece_z[i] = std::move(fw.pieces_z);
            }
            // v24: mixing (mix-v1), for a file of 4 KiB to 16 MiB: first its start (up to 256 KiB)
            // against LZMA2's estimate of it, and the whole only where the start comes out at least
            // 3% smaller (mixing takes about 2.5 s a megabyte, coding and decoding alike). Try every
            // way (rope_search_every_wave): every file, whole, of any size, with no test first.
            // v26: mix-v2 in its place; as a picture where the rope's best wave reads it as one (8-bit
            // values predicted from the line before, P2 to P4, its line a whole number of steps of 1 to
            // 4, two lines or more: so W / S pixels wide, S bytes a pixel); else, for a file not text,
            // as one where a shape guessed from its bytes (picture_shape) makes its start smaller than
            // as bytes; else as bytes.
            const bool every = rope_search_every_wave();
            // Prioritise Decoding Speed (prioritise_decoding): no file mixed (r.mix_skipped counts them).
            const bool decoding_first = prioritise_decoding();
            // v33 (reopened 3 November 2026): a web text under 4 KiB mixed too, where it is 128 bytes or
            // more: primed on MDN's examples, mixing makes such a page smaller than brotli does
            // (Edward's sieve.html, 3,878 bytes: brotli 1,121, primed 815; results/web-dictionary-2026-11-03.md).
            const bool small_web = primer_on && !program && bytes[i].size() >= 128 && bytes[i].size() < 4096 && text_like(bytes[i]) && web_like(bytes[i]);
            if (mix_on && decoding_first) got.decoding_first = true;
            std::string mixed_said = !mix_on ? "" : decoding_first ? "mixing not tried (decoding first)" : "mixing not tried";
            if (mix_on && !decoding_first && !every)
            {
                if (bytes[i].size() < 4096 && !small_web) mixed_said = "mixing not tried (under 4 KiB)";
                else if (bytes[i].size() > (size_t(16) << 20)) mixed_said = "mixing not tried (over 16 MiB: Try every way mixes a file of any size)";
            }
            if (mix_on && !decoding_first && stop_requested()) mixed_said = "mixing not tried (stopped)";
            if (mix_on && fw.runs) mixed_said = "mixing not tried (a repeating byte or pattern: its segments cost a few bytes each)";
            if (mix_on && !decoding_first && !stop_requested() && !fw.runs && (every || ((bytes[i].size() >= 4096 || small_web) && bytes[i].size() <= (size_t(16) << 20))))
            {
                const timings::Scope t("pack.mix");
                const size_t sn = std::min<size_t>(bytes[i].size(), size_t(256) << 10);
                const std::vector<uint8_t> start(bytes[i].begin(), bytes[i].begin() + std::ptrdiff_t(sn));
                const RopeParams& rp = fw.rope;
                const bool picture = !program && mix2_on && rp.bits == 8 && rp.phases >= 2 && rp.step >= 1 && rp.step <= 4 && rp.width > rp.step &&
                                     rp.width % rp.step == 0 && rp.width / rp.step <= (uint32_t(1) << 24) &&
                                     uint64_t(rp.width) * 2 <= bytes[i].size(); // (two whole lines at least)
                uint32_t pw = picture ? rp.width / rp.step : 0, pc = picture ? rp.step : 1;
                // (Else a shape guessed from the bytes alone, weighed on the start against them as bytes.)
                // v32: a PNG's pixels carried for stb ("stb") or unfiltered ("skr") have
                // their shape in the recipe, which is weighed in its place: the rope's reading of a
                // screenshot can be a few bytes wide (ROADMAP D.2).
                std::optional<std::pair<uint32_t, uint32_t>> guessed;
                // (And where the rope's reading is a picture under 16 wide: a wave whose line is a pixel
                // or two, predicting each pixel from the one before, which gives mixing no rows. 2
                // November 2026: six-colour drawings of 320 by 240 read by the rope as 3 wide.)
                if (mix2_on && !program && (!picture || pw < 16)) guessed = picture_shape(bytes[i]);
                uint32_t palette = 0; // (v33 draft: P, its colours where taken)
                std::optional<std::pair<uint32_t, uint32_t>> known = pixels_shape_on && !program ? recipe_shape(files[i]->remake, bytes[i]) : std::nullopt;
                // (v34: a picture of plain pixels, its shape from its own header)
                bool from_header = !known && instructions_on && !program && files[i]->remake.empty() && (known = header_shape(bytes[i]));
                // (v34: an opened TIFF's pixels, their shape from its tags)
                if (!known && instructions_on && !program && files[i]->remake.rfind("tiff ", 0) == 0)
                    if (const auto ts = tiff_shapes.find(files[i]->path); ts != tiff_shapes.end()) known = ts->second, from_header = true;
                // (e1: E1 for a program, v34; under Balanced weighed against mixing without it, below. Given
                // to each call, not shared, as the two are mixed side by side.)
                auto code_of = [&](std::span<const uint8_t> f, std::string& way_text, uint32_t w, uint32_t c, const MixDictionary* words = nullptr,
                                   uint32_t primer = 0, bool e1 = true) {
                    if (mix4_on)
                    {
                        Mix4Params base = mix4_for(f.size(), w, c, words ? word_size : 0, words && by_use_on);
                        base.x86 = program;
                        base.instructions = program && instructions_on && e1; // (v34, E1)
                        base.primer = primer; // (v33, weighed below)
                        if (w && c >= 2) base.palette = palette; // (v33 draft, weighed below)
                        std::shared_ptr<const std::vector<uint8_t>> made;
                        const Mix4Params mp = with_ways(base, f, words, &made);
                        way_text = "mix4 " + mp.text();
                        if (made) return std::vector<uint8_t>(*made); // (the trial's own code: the same call, made once)
                        return mix4_code(f, mp, words);
                    }
                    if (words)
                    {
                        const Mix3Params mp = Mix3Params::for_size(f.size(), 60);
                        way_text = "mix3 " + mp.text();
                        return mix3_code(f, mp, *words);
                    }
                    if (!mix2_on)
                    {
                        const MixParams mp = MixParams::for_size(f.size());
                        way_text = "mix " + mp.text();
                        return mix_code(f, mp);
                    }
                    const Mix2Params mp = Mix2Params::for_size(f.size(), w, c);
                    way_text = "mix2 " + mp.text();
                    return mix2_code(f, mp);
                };
                uint64_t ms = 0;
                std::string unused;
                // (Each trial on its start said in the file's line: every way tried, and what it came to.)
                std::string tests;
                auto test_said = [&](const std::string& what, uint64_t n) { tests += (tests.empty() ? "" : ", ") + what + " " + std::to_string(n); };
                if ((!every && !program) || guessed || known)
                {
                    ms = code_of(start, unused, pw, pc).size();
                    test_said(pw ? "as a picture " + std::to_string(pw) + " wide, " + std::to_string(pc) + " a pixel (the rope's shape)" : std::string("as bytes"), ms);
                }
                if (guessed)
                {
                    const uint64_t as_picture = code_of(start, unused, guessed->first, guessed->second).size();
                    test_said("as a picture " + std::to_string(guessed->first) + " wide, " + std::to_string(guessed->second) + " a pixel (a shape guessed from its bytes)",
                              as_picture);
                    // (A shape guessed from the bytes alone is taken only where it beats them by 2%:
                    // a near tie on the start is no guide to the whole, as a picture's mixing uses
                    // shorter contexts. Silesia's mozilla, 2 November 2026: a shape 48 wide won its
                    // start by 0.56% and lost the whole, 13,373,422 bytes against 13,318,505 as bytes;
                    // shapes that were pictures won by more, a designed diagonal 7.07%, a MIDI 4.41%.
                    // Where the start is the whole file it is no sample: the smaller is taken.)
                    if (sn == bytes[i].size() ? as_picture < ms : as_picture + as_picture / 50 < ms)
                    {
                        ms = as_picture;
                        pw = guessed->first;
                        pc = guessed->second;
                    }
                }
                if (known)
                {
                    const auto [kw, kc] = *known;
                    if (kw != pw || kc != pc)
                    {
                        const uint64_t as_known = code_of(start, unused, kw, kc).size();
                        test_said("as a picture " + std::to_string(kw) + " wide, " + std::to_string(kc) + (from_header ? " a pixel (its header's shape)" : " a pixel (the PNG's own shape)"), as_known);
                        if (as_known < ms)
                        {
                            ms = as_known;
                            pw = kw;
                            pc = kc;
                        }
                    }
                    // (v34: and a header's rows as pictures of one byte a pixel, each channel's
                    // neighbour beside it. On 24 pictures, 6 in four formats, the two shapes made them
                    // 0.62% smaller together, photographs 2.3% to 8.2%; a screenshot whose start took the
                    // rows by 1.1% came out 1.26% larger whole, and weighing its middle too lost the
                    // photographs' gains without saving it: results/plain-pictures-2026-11-08.md.)
                    if (from_header && kc > 1 && (uint64_t(kw) * kc != pw || pc != 1) && uint64_t(kw) * kc <= (1u << 24))
                    {
                        const uint64_t as_rows = code_of(start, unused, kw * kc, 1).size();
                        test_said("as a picture " + std::to_string(kw * kc) + " wide, 1 a pixel (its header's rows)", as_rows);
                        if (as_rows < ms)
                        {
                            ms = as_rows;
                            pw = kw * kc;
                            pc = 1;
                        }
                    }
                }
                // v33 draft (2 November 2026): a picture of 2 to 4 bytes a pixel holding 256 colours or
                // fewer, mixed as its palette's indices and its palette (mix-v4's P), weighed on its
                // start against its pixels, the smaller kept. 17 of the hallway's screenshots
                // (stb_image_write's PNGs, 3 to 21 colours), carried as their pixels: 185,088 bytes
                // together, 159,087 as indices (results/palette-2026-11-02.md).
                if (palette_on && mix4_on && pw && pc >= 2 && pc <= 4 && !stop_requested())
                    if (const uint32_t n = colours_of(bytes[i], pc); n >= 1 && n <= 256)
                    {
                        if (ms == 0) ms = code_of(start, unused, pw, pc).size();
                        palette = n;
                        const std::span<const uint8_t> whole_pixels(start.data(), start.size() - start.size() % pc);
                        const uint64_t with = code_of(whole_pixels, unused, pw, pc).size() + (start.size() - whole_pixels.size());
                        test_said("as a palette of " + std::to_string(n) + " colours", with);
                        if (with < ms) ms = with;
                        else palette = 0;
                    }
                // v27: a text not taken as a picture with the word list too (scowl-en-60, where it can be
                // had), weighed on its start against it without: the smaller kept.
                const MixDictionary* words = nullptr;
                if (mix3_on && pw == 0 && !program && mix_words() && text_like(start))
                {
                    try
                    {
                        const MixDictionary& list = mix_words()(word_key);
                        if (ms == 0)
                        {
                            ms = code_of(start, unused, 0, 1).size();
                            test_said("as bytes", ms);
                        }
                        const uint64_t with = code_of(start, unused, 0, 1, &list).size();
                        test_said("with the word list", with);
                        if (with < ms)
                        {
                            ms = with;
                            words = &list;
                        }
                    }
                    catch (const std::exception& x)
                    {
                        tests += std::string(tests.empty() ? "" : ", ") + "the word list not to be had here"; // (mix-v2 alone)
                        std::lock_guard<std::mutex> lock(words_missing_mx);
                        if (words_missing.empty())
                        {
                            // (Its first line, without where it looked: "... Looked in:" and the places.)
                            std::string why = x.what();
                            if (const size_t cut = std::min(why.find('\n'), why.find(" Looked in:")); cut != std::string::npos) why.resize(cut);
                            if (!why.empty() && why.back() == '.') why.pop_back();
                            words_missing = why;
                        }
                    }
                }
                // v33 (reopened 3 November 2026): a web text (web_like) mixed with the model primed on
                // MDN's examples (W1), with the word list where that was taken, weighed on its start
                // against the best above, the smaller kept. On pages none of it was learnt from, 10.6%
                // under brotli (258 pages saved in 2014) and 18.1% under (Edward's 11; results/
                // web-dictionary-2026-11-03.md).
                uint32_t primed = 0;
                if (primer_on && pw == 0 && !program && text_like(start) && web_like(start) && !stop_requested())
                {
                    try
                    {
                        if (ms == 0)
                        {
                            ms = code_of(start, unused, 0, 1, words).size();
                            test_said(words ? "with the word list" : "as bytes", ms);
                        }
                        const uint64_t with = code_of(start, unused, 0, 1, words, 1).size();
                        test_said("primed on the web dictionary", with);
                        if (with < ms)
                        {
                            ms = with;
                            primed = 1;
                        }
                    }
                    catch (const std::exception&)
                    {
                        tests += std::string(tests.empty() ? "" : ", ") + "the web dictionary not to be had here";
                    }
                }
                // (A program is mixed whole, its start no guide: of the 16 above, 5 that came out
                // smaller whole were not 3% smaller on their first 256 KiB, cmake 9% larger there.)
                const bool tried = every || program || [&] {
                    if (sn == bytes[i].size()) take_figure(); // (the file is its start: its figure is read here)
                    const uint64_t ls = sn == bytes[i].size() ? fw.lzma2 : estimate(start);
                    return ms * 100 < ls * 97;
                }();
                if (!tried) mixed_said = "mixing's test on its start " + std::to_string(ms) + " (not 3% under LZMA2's, so not tried whole)";
                if (!tests.empty())
                    mixed_said += std::string(mixed_said.empty() ? "" : " ") + "[mixing on its first " + std::to_string(sn) + " bytes: " + tests + "]";
                if (tried)
                {
                    std::string mix_way;
                    std::vector<uint8_t> mc;
                    // (Balanced, a program under the v34: E1 decodes about 45% slower than mixing
                    // without it (results/x86-instructions-2026-11-07.md), so it is asked half as much
                    // again, 6% of the file against mixing's 4%: the program mixed without it too, and the
                    // cheaper of the two, counting each its share, kept. 7 November 2026. The two mixed side
                    // by side, each on its own thread (12 November 2026, the mixing speed pass): the same two
                    // codes, in the time of the longer.)
                    uint64_t floor_here = balanced_floor(bytes[i].size());
                    if (program && instructions_on && priority() == Priority::balanced && !stop_requested())
                    {
                        const uint64_t e1_floor = floor_here * 3 / 2;
                        std::string plain_way;
                        std::vector<uint8_t> plain;
                        // (Side by side only where memory allows a second mixer beside this worker's
                        // own: the workers were counted at one mixer each, and two at once on every
                        // worker could run the machine short; else one after the other, as before 12
                        // November. The same two codes either way; review 1, 14 November 2026.)
                        const uint64_t free_now = memory_free();
                        const bool side_by_side = workers == 1 || (free_now && free_now / 2 >= mixer + uint64_t(bytes[i].size()) * 2);
                        for_each_index(2, side_by_side ? 2 : 1, [&](size_t k) {
                            if (k == 0) mc = code_of(bytes[i], mix_way, pw, pc, words, primed, true);
                            else plain = code_of(bytes[i], plain_way, pw, pc, words, primed, false);
                        });
                        if (plain.size() + floor_here <= mc.size() + e1_floor)
                        {
                            mc = std::move(plain);
                            mix_way = plain_way;
                        }
                        else floor_here = e1_floor;
                    }
                    else mc = code_of(bytes[i], mix_way, pw, pc, words, primed, true);
                    uint64_t len = mc.size(), vl = 1;
                    while (len >>= 7) ++vl;
                    mixed_said = mix_way + " " + std::to_string(mc.size() + vl) + (tests.empty() ? "" : " [mixing on its first " + std::to_string(sn) + " bytes: " + tests + "]");
                    note_mixed(sha[i], mix_way, mc.size() + vl); // (for the weighing)
                    // Against LZMA2 (the file carried as it is), by a margin, 64 bytes and 0.25%: LZMA2's
                    // figure here is its estimate (preset 6), which can come out above the stream as
                    // made. (Edward's JPEGs, 1 November 2026: five of 58 KB to 176 KB were mixed with Try
                    // every way for 18 to 225 bytes more than LZMA2 made them, their estimates 0.06% to
                    // 0.26% over the stream and their mixing codes no smaller than it; Silesia's mozilla
                    // with the v33 draft's match ways mixed 0.43% under LZMA2, its estimate a little under
                    // the stream: 0.25% keeps the five and takes mozilla, 0.5% kept both.)
                    take_figure();
                    uint64_t margin = 64 + best / 400;
                    // (A bar that rises with the file, as its install's time does (IDEAS 19.112, "a larger gain
                    // asked of a slower decode"; 6 November 2026): over 16 MiB, mixing kept only where it is
                    // 1% under LZMA2 and 0.5% more each 100 MB, as mixing decodes at 0.5 to 2 MB a second
                    // against LZMA2's tens: Silesia's mozilla, 51 MB, was 0.43% under and installed in 96 s
                    // against 3, below the bar (1.25%); enwik8, 13% under, and enwik9, 12.6%, above theirs
                    // (1.5% and 6%). Not where Try every way was asked for itself: size, at any cost.)
                    if (bytes[i].size() > (size_t(16) << 20) && !(rope_search_every_wave() && !optimise_search()))
                        margin = std::max<uint64_t>(margin, uint64_t(double(best) * (0.01 + 0.005 * double(bytes[i].size()) / 1e8)));
                    // (The rising bar against whatever is best before mixing, not only LZMA2: a FLAC,
                    // which LZMA2 cannot shrink, had the rope as its best, and was mixed for 0.56% at
                    // 52 MB, slow to install; 6 November 2026.)
                    // (Balanced: mixing's code 4% of the file under the quickest of the other ways,
                    // or more; balanced_floor, mix.hpp.)
                    margin = std::max<uint64_t>(margin, floor_here);
                    const bool barred = margin > 64 + best / 400;
                    const uint64_t need = way.empty() || barred ? best - std::min<uint64_t>(best, margin) : best;
                    if (barred && mc.size() + vl < (way.empty() ? best - std::min<uint64_t>(best, 64 + best / 400) : best) && mc.size() + vl >= need)
                    {
                        char bar[160];
                        if (floor_here == margin && floor_here)
                            std::snprintf(bar, sizeof bar, " (smaller, but not by Balanced's %u%% of the file: kept quick to install)",
                                          unsigned(floor_here * 100 / std::max<uint64_t>(bytes[i].size(), 1)));
                        else
                            std::snprintf(bar, sizeof bar, " (smaller, but not by the bar for a file this size, %.2f%%: kept quick to install)",
                                          100.0 * double(margin) / double(std::max<uint64_t>(best, 1)));
                        mixed_said += bar;
                    }
                    if (mc.size() + vl < need)
                    {
                        best = mc.size() + vl;
                        way = mix_way;
                        code = std::move(mc);
                        params = RopeParams{};
                        piece_z[i].clear();
                    }
                }
            }
            take_figure(); // (not mixed after all, stopped: its figure all the same)
            // What each way came to, and the one taken, said once for the file (Keep a log keeps it: the
            // window shows it only until the next; it is where a folder's bytes went, file by file).
            {
                std::string said = "file " + std::to_string(i + 1) + " of " + std::to_string(files.size()) + ": " + files[i]->path + ", " +
                                   std::to_string(bytes[i].size()) + " bytes: " +
                                   (program ? "a program, LZMA2 with the x86 filter about " + std::to_string(fw.lzma2)
                                    : fw.runs ? std::to_string(fw.runs) + " segment(s) of a repeating byte or pattern, LZMA2 about " + std::to_string(fw.lzma2) + ", rope " +
                                                    std::to_string(fw.rope_bytes) + " (" + fw.rope.text() + ", not searched)"
                                    : !fw.rope_said.empty() ? "LZMA2 about " + std::to_string(fw.lzma2) + ", rope " + fw.rope_said
                                            : "LZMA2 about " + std::to_string(fw.lzma2) + ", rope " + std::to_string(fw.rope_bytes) + " (" + fw.rope.text() + ")");
                if (fw.has_pieces) said += ", pieces " + std::to_string(fw.pieces_bytes);
                else if (!fw.pieces_said.empty()) said += ", pieces not cut (" + fw.pieces_said + ")";
                if (!mixed_said.empty()) said += ", " + mixed_said;
                said += "; taken: " + (way.empty() ? std::string(program ? "LZMA2, in the x86 stream with the other programs" : "LZMA2, in the lzma2 stream with the others")
                                                   : way.substr(0, way.find(' '))) + ", " +
                        std::to_string(best) + " bytes";
                progress(said);
            }
            got.way = std::move(way);
            got.code = std::move(code);
            got.params = params;
            got.done = true;
        }, true);
        r.word_list_missing = words_missing;
        for (const size_t i : todo)
        {
            Found& got = found[i];
            r.rope_tried += got.tried;
            if (got.decoding_first) ++r.decoding_first;
            if (!got.done || got.way.empty())
            {
                piece_z[i].clear(); // (a file whose work was stopped part way is carried as it is)
                continue;
            }
            std::string way = std::move(got.way);
            std::vector<uint8_t> code = std::move(got.code);
            const RopeParams params = got.params;
            rope_codes[i] = std::move(code);
            rope_params[i] = params;
            files[i]->way = way;
            m.roped = true;
            if (way.rfind("mix ", 0) == 0 || way.rfind("mix2 ", 0) == 0 || way.rfind("mix3 ", 0) == 0 || way.rfind("mix4 ", 0) == 0)
            {
                mixed = true; // v24
                if (way.rfind("mix2 ", 0) == 0) mixed2 = true; // v26
                if (way.rfind("mix3 ", 0) == 0) mixed3 = true; // v27
                if (way.rfind("mix4 ", 0) == 0) mixed4 = true; // v28
                continue;
            }
            if (way.rfind("pieces ", 0) == 0)
            {
                m.pieces = true; // v13
                ++r.pieces;
                r.pieces_lzma2 += piece_z[i].size();
                r.pieces_rope += bytes[i].size() - piece_z[i].size();
            }
            if (params.columns) m.rope_columns = true;    // v9
            if (params.columns == 2) m.rope_lines = true; // v10
            if (params.grouped) m.rope_groups = m.rope_lines = true; // v11 (which reads v10's ways too)
            if (params.above) m.rope_above = true;                   // v15
            if (rope_v6(params)) rope_triangle = true;               // v23
        }
    }

    // v29: the files mixed one by one (not as pictures, which have models of their own) mixed together
    // instead, in the stream the files carried as they are share: each mixed alone starts from nothing,
    // together each starts from what the files before taught (Sieve's tools, 63 files: 349,689 bytes
    // apart, 239,547 together). Where the stream with them, mixed whole, comes out smaller than their
    // codes and the stream without them (by LZMA2's estimate), they are carried as they are, and the
    // stream's code made here is the one used below. Not with Prioritise Decoding Speed (as mixing).
    // v30: files mixed together in groups of at most 8 MiB, each decoded as one and the groups at
    // once: every file that compresses and is carried as it is or would be mixed alone (not as a
    // picture, which has models of its own; not one already compressed, which mixing cannot help
    // and only slows), in the listing's order, cut where the next would take a group past 8 MiB.
    // A group is kept where it, mixed, is smaller than its files apart (the codes of those mixed
    // alone, and LZMA2's estimate of the rest). Measured (27 October 2026) on 34 MB of Sieve's files
    // that compress: alone 5,740,563 bytes; in groups of 4 MiB 5,259,051, of 8 MiB 4,884,492, of 16
    // MiB 4,681,922, all as one 4,694,273 (mixing's tables are full by then); by kind of file rather
    // than the listing's order, 0.4% smaller (not worth a way to say it). Groups are mixed at once too,
    // on as many threads as the memory free holds them (the groups, so the instructions, are the same
    // at any count). Not with Prioritise Decoding Speed (as mixing).
    auto weigh_against_stream = [&](std::initializer_list<int> passes_wanted) {
        if (!mix_groups_on || prioritise_decoding() || stop_requested()) return;
        const timings::Scope t("pack.mix_against_stream");
        // (v33 draft: a third time, the programs mixed through the x86 filter against the x86
        // stream they would otherwise share, which is where they go back to.)
        for (const int pass : passes_wanted)
        {
            const bool pictures = pass == 1, programs = pass == 2;
            std::vector<char> back(files.size(), 0);
            uint64_t codes = 0;
            size_t n_back = 0;
            for (size_t i = 0; i < files.size(); ++i)
            {
                const std::string& w = files[i]->way;
                const bool alone = w.rfind("mix2 ", 0) == 0 || w.rfind("mix3 ", 0) == 0 || w.rfind("mix4 ", 0) == 0;
                const bool grouped = w.rfind("mixt ", 0) == 0 || w == "mixn";
                const bool filtered = alone && w.size() >= 2 && w.compare(w.size() - 2, 2, " X") == 0;
                if (filtered != programs) continue;
                if (!(alone && (w.find(" I") != std::string::npos) == pictures) && !(grouped && !pictures && !programs)) continue;
                back[i] = 1;
                ++n_back;
                uint64_t len = rope_codes[i].size(), vl = 1;
                while (len >>= 7) ++vl;
                codes += (rope_codes[i].empty() ? 0 : rope_codes[i].size() + vl) + 5;
            }
            if (!n_back || stop_requested()) continue;
            progress(std::string(programs ? "the programs mixed" : "the files mixed") + (pictures ? " as pictures" : "") + ", weighed against the stream they would share");
            const char* home = programs ? "x86" : "raw";
            auto stream_of = [&](bool with) {
                std::vector<uint8_t> out;
                for (size_t i = 0; i < files.size(); ++i)
                    if (files[i]->way == home || (with && back[i])) out.insert(out.end(), bytes[i].begin(), bytes[i].end());
                    else if (programs) continue;
                    else if (files[i]->way.rfind("pieces ", 0) == 0) out.insert(out.end(), piece_z[i].begin(), piece_z[i].end());
                    else if (is_delta[i]) out.insert(out.end(), delta_scripts[i].begin(), delta_scripts[i].end());
                return out;
            };
            // (one file with nothing else in the stream was weighed against LZMA2 of itself already)
            if (n_back < 2 && stream_of(false).empty()) continue;
            // (The stream with the files is no smaller than the stream without them, so they come
            // back only where their codes are more than 64 bytes and 0.5% of all: where they cannot
            // be, the stream with them is not estimated. Where their codes are a small share of the
            // stream's bytes, the stream without them is estimated first, alone, to see; else both at
            // once, as the wait is the same. Either way the same files come back.)
            std::vector<uint64_t> both(2, 0);
            uint64_t raw_without = 0;
            for (size_t i = 0; i < files.size(); ++i)
                if (files[i]->way == home) raw_without += bytes[i].size();
            const bool first_alone = codes * 600 < raw_without;
            auto estimate_here = [&](const std::vector<uint8_t>& st) {
                return st.empty() ? 0 : programs ? pack_stream(st, dictionary_for(st.size()), true, 6, false, true).size() : estimate(st);
            };
            for_each_index(first_alone ? 1 : 2, 2, [&](size_t k) { both[k] = estimate_here(stream_of(k == 1)); });
            const bool cannot = codes <= 64 + (both[0] + codes) / 200;
            if (first_alone && !cannot)
            {
                if (stop_requested()) continue; // (asked to stop: mixing kept)
                both[1] = estimate_here(stream_of(true));
            }
            const uint64_t now = both[0] + codes, as_is = both[1];
            const bool take = !cannot && as_is + 64 + now / 200 < now;
            progress(std::string(pictures ? "pictures" : programs ? "programs" : "files") + " mixed: " + std::to_string(now) + " bytes (" + std::to_string(n_back) + " files' codes " + std::to_string(codes) +
                     ", the stream " + std::to_string(both[0]) + "); " +
                     (cannot ? std::string("their codes too few to come back (not weighed in the stream)") : "all in the stream: " + std::to_string(as_is)) +
                     (take ? "; the stream taken" : "; mixing kept"));
            if (!take) continue;
            for (size_t i = 0; i < files.size(); ++i)
                if (back[i])
                {
                    files[i]->way = home;
                    rope_codes[i].clear();
                    rope_params[i] = RopeParams{};
                }
            r.unmixed += n_back;
            r.unmixed_mixed += now;
            r.unmixed_stream += as_is;
            if (pass == 0)
            {
                r.mix_groups = r.mix_group_files = 0;
                r.mix_group_bytes = r.mix_group_apart = r.mix_group_code = 0;
            }
            m.roped = std::any_of(files.begin(), files.end(), [](const auto& f) { return f->way.rfind("rope ", 0) == 0 || f->way.rfind("pieces ", 0) == 0 || f->way.rfind("mix", 0) == 0 || f->way == "runs"; });
        }
        };
    // (SIEVE_MIX_ORDER=stream-first in the environment, for measuring which order pays: the files
    // mixed alone weighed against the stream before the groups are made, and where the stream takes
    // them, no groups made at all. mozilla taken apart, 2 November 2026: of about 313 processor
    // seconds spent mixing, all but its 7 pictures undone by the weighing after the groups.)
    const char* order_env = std::getenv("SIEVE_MIX_ORDER");
    bool groups_skipped = false;
    if (order_env && std::string(order_env) == "stream-first")
    {
        const size_t was = r.unmixed;
        weigh_against_stream({0});
        groups_skipped = r.unmixed > was;
        if (groups_skipped) progress("the files mixed alone went back to the stream: no groups made (SIEVE_MIX_ORDER=stream-first)");
    }
    if (!groups_skipped && mix_groups_on && !prioritise_decoding() && !stop_requested())
    {
        const timings::Scope t("pack.mix_groups");
        // Groups of up to 8 MiB: a group decodes on one thread (about 0.6 MB a second), so the largest
        // group sets the install's time. Sieve's data folder (27 October 2026, four threads), size then
        // install: v29 3,160,426 bytes in 12.4 s; groups of 4 MiB 3,154,427 in 9.9 s; 8 MiB 3,100,643
        // in 14.1 s; 16 MiB 3,099,798 in 28.6 s. (On 34 MB of the repository's texts 16 MiB was 4%
        // smaller than 8.) The size is the packer's choice: a reader takes a group of any size.
        // (SIEVE_MIX_GROUP_BYTES=N in the environment: groups of at most N bytes instead, for testing
        // with small files what happens past a group's end)
        const char* group_env = std::getenv("SIEVE_MIX_GROUP_BYTES");
        const uint64_t kGroup = group_env && *group_env ? std::max<uint64_t>(1, std::strtoull(group_env, nullptr, 10)) : uint64_t(8) << 20;
        // A file mixed alone as a picture, or carried by the rope, may cost less in a group than alone:
        // its way was chosen against it alone, not against what it shares with the group. Such a file
        // is a candidate too, and a group holding one is weighed with it and without it (each its own
        // way), the smaller kept. (Edward, 1 November 2026: Try every way, which mixes more files alone,
        // made docs/ 1,069,076 bytes where the defaults made 1,056,189.)
        std::vector<char> optional(files.size(), 0);
        std::vector<size_t> cand;
        for (size_t i = 0; i < files.size(); ++i)
        {
            const std::string& w = files[i]->way;
            const bool mixed_alone = w.rfind("mix2 ", 0) == 0 || w.rfind("mix3 ", 0) == 0 || w.rfind("mix4 ", 0) == 0;
            const bool alone = mixed_alone && w.find(" I") == std::string::npos;
            // (a program mixed through the x86 filter stays out: a group's mixing has no filter)
            if (mixed_alone && w.size() >= 2 && w.compare(w.size() - 2, 2, " X") == 0) continue;
            optional[i] = (mixed_alone && !alone) || w.rfind("rope ", 0) == 0;
            // (Balanced: a picture mixed alone or a file the rope carries stays as it is, and one LZMA2
            // carries is optional, the group weighed with it and without it, its bytes asked to save
            // 4% to be mixed: a group decodes on one thread, and docs/ with two screenshots' pixels in
            // its texts' group, 7.3 MB, installed in 6.9 s against Size's 4.8; 7 November 2026)
            if (priority() == Priority::balanced && optional[i]) continue;
            if (priority() == Priority::balanced && w == "raw") optional[i] = 1;
            if ((!alone && w != "raw" && !optional[i]) || bytes[i].empty() || bytes[i].size() > kGroup) continue;
            {
                // (already compressed, carried as it is or mixed alone for the little mixing finds in it:
                // LZMA2 makes its start no smaller than 95% of it)
                const size_t sn = std::min<size_t>(bytes[i].size(), size_t(256) << 10);
                if (sn >= 64 && double(estimate(std::vector<uint8_t>(bytes[i].begin(), bytes[i].begin() + std::ptrdiff_t(sn)))) >= 0.95 * double(sn)) continue;
            }
            cand.push_back(i);
        }
        std::vector<std::vector<size_t>> groups;
        uint64_t in_group = 0;
        for (const size_t i : cand)
        {
            if (groups.empty() || in_group + bytes[i].size() > kGroup) groups.emplace_back(), in_group = 0;
            groups.back().push_back(i);
            in_group += bytes[i].size();
        }
        // (a group of one file mixed alone already is that file's own code: left as it is)
        struct Made
        {
            std::vector<uint8_t> code;
            std::string params;
            uint64_t apart = 0, total = 0;
            uint64_t from_lzma2 = 0; // (the bytes of its files LZMA2 would carry: Balanced asks 4% of them)
            bool kept = false;
            std::vector<size_t> members; // the group's files as kept (without its optional ones, where that was smaller)
        };
        std::vector<Made> made(groups.size());
        const uint64_t free = memory_free(), each = (uint64_t(16) << 22) * 4 + (uint64_t(48) << 20);
        const unsigned at_once = unsigned(std::clamp<uint64_t>(free ? free / 2 / each : 2, 1, pack_threads()));
        progress("the files mixed together, in groups");
        // A file's own code with its length's varint, as the rope stream carries it.
        auto own = [&](size_t i) {
            uint64_t len = rope_codes[i].size(), vl = 1;
            while (len >>= 7) ++vl;
            return rope_codes[i].size() + vl;
        };
        // One group's files mixed together: its code, and whether it is smaller than its files apart.
        auto mix_group = [&](const std::vector<size_t>& members) {
            Made d;
            d.members = members;
            std::vector<uint8_t> joined, rest;
            uint64_t apart = 0;
            for (const size_t i : members)
            {
                joined.insert(joined.end(), bytes[i].begin(), bytes[i].end());
                if (files[i]->way == "raw") rest.insert(rest.end(), bytes[i].begin(), bytes[i].end());
                else
                {
                    uint64_t len = rope_codes[i].size(), vl = 1;
                    while (len >>= 7) ++vl;
                    apart += rope_codes[i].size() + vl;
                }
            }
            if (!rest.empty()) apart += estimate(rest);
            // The word list where the group's start is text and it makes that start smaller.
            const size_t sn = std::min<size_t>(joined.size(), size_t(256) << 10);
            const std::span<const uint8_t> start(joined.data(), sn);
            const MixDictionary* words = nullptr;
            if (text_like(start) && mix_words())
                try
                {
                    const MixDictionary& list = mix_words()(word_key);
                    // (with the list and without, at once where the cores allow: the same two sizes)
                    size_t sizes[2] = {0, 0};
                    for_each_index(2, pack_threads(), [&](size_t k) {
                        sizes[k] = k == 0 ? mix4_code(start, mix4_for(sn, 0, 1, word_size, by_use_on), &list).size() : mix4_code(start, mix4_for(sn)).size();
                    });
                    if (sizes[0] < sizes[1]) words = &list;
                }
                catch (const std::exception&)
                {
                    // (no word list here: without it)
                }
            Mix4Params base = mix4_for(joined.size(), 0, 1, words ? word_size : 0, words && by_use_on);
            base.primer = primer_for(start, words);
            const Mix4Params mp = with_ways(base, joined, words);
            d.code = mix4_code(joined, mp, words);
            d.params = mp.text();
            d.apart = apart;
            d.total = joined.size();
            d.from_lzma2 = rest.size();
            uint64_t len = d.code.size(), vl = 1;
            while (len >>= 7) ++vl;
            // (its way's text, "mixt ... T<bytes>" and the others' "mixn", against theirs: counted as their length)
            // (Balanced: the files LZMA2 carried, now to be mixed, 4% of their bytes under it too)
            d.kept = d.code.size() + vl + d.params.size() + 24 + 5 * members.size() + balanced_floor(rest.size()) < apart;
            return d;
        };
        // What a group costs as made: its code and ways where kept, else its files apart.
        auto cost = [&](const Made& d) {
            uint64_t len = d.code.size(), vl = 1;
            while (len >>= 7) ++vl;
            return d.kept ? d.code.size() + vl + d.params.size() + 24 + 5 * d.members.size() + balanced_floor(d.from_lzma2) : d.apart;
        };
        // (Each group's share of the cores, for its own weighings at once: 6 November 2026, docs/'s one
        // group of 24 files, with and without its optional files and each of their trials one after
        // another, was 14 s of the folder's 46 on one core.)
        const unsigned groups_at_once = unsigned(std::max<size_t>(1, std::min<size_t>(groups.size(), at_once)));
        const unsigned group_share = std::max(1u, pack_threads() / groups_at_once);
        // (A group of files every one mixed alone as a picture is not mixed together: mixing's groups
        // have no picture's shape, so their pixels are mixed as bytes, and lose. 6 November 2026,
        // docs/: five groups of three hallway screenshots, 8.3 MB each, came to 1.9 to 3 times their
        // own codes, 81,311 bytes against 29,435 at best, and took most of the folder's 15 s of
        // groups.)
        auto all_pictures = [&](const std::vector<size_t>& members) {
            for (const size_t i : members)
            {
                const std::string& w = files[i]->way;
                if (!((w.rfind("mix2 ", 0) == 0 || w.rfind("mix4 ", 0) == 0) && w.find(" I") != std::string::npos)) return false;
            }
            return true;
        };
        std::vector<char> pictures_only(groups.size(), 0);
        for (size_t g = 0; g < groups.size(); ++g) pictures_only[g] = groups[g].size() >= 2 && all_pictures(groups[g]);
        for_each_index(groups.size(), at_once, [&](size_t g) {
            if (stop_requested() || groups[g].size() < 2 || pictures_only[g]) return;
            const InnerThreads inner(group_share);
            std::vector<size_t> without;
            uint64_t theirs = 0;
            for (const size_t i : groups[g])
                if (optional[i]) theirs += files[i]->way == "raw" ? estimate(bytes[i]) : own(i); // (Balanced: LZMA2's, for one it carries)
                else without.push_back(i);
            // (with its optional files and, where it has any, without them: both at once, where the
            // share allows, the same two weighed as before)
            const bool both = without.size() < groups[g].size() && without.size() >= 2;
            Made with, alone;
            for_each_index(both ? 2 : 1, pack_threads(), [&](size_t k) {
                const InnerThreads half(both ? std::max(1u, group_share / 2) : group_share);
                if (k == 0) with = mix_group(groups[g]);
                else if (!stop_requested()) alone = mix_group(without);
            });
            if (without.size() < groups[g].size() && !stop_requested())
            {
                // (without its optional files, they carried their own ways: weighed whole against it)
                if (without.size() < 2)
                {
                    alone.members = without;
                    for (const size_t i : without) alone.apart += files[i]->way == "raw" ? estimate(bytes[i]) : own(i);
                }
                if (cost(alone) + theirs < cost(with)) with = std::move(alone);
            }
            made[g] = std::move(with);
        });
        for (size_t g = 0; g < groups.size(); ++g)
        {
            const std::vector<size_t>& members = made[g].members;
            if (pictures_only[g])
                progress("group " + std::to_string(g + 1) + ": " + std::to_string(groups[g].size()) + " files from " + files[groups[g].front()]->path + " to " +
                         files[groups[g].back()]->path + ", each mixed alone as a picture: not mixed together (as bytes, without their shapes)");
            if (members.size() >= 2 && made[g].total) // (said once a group: Keep a log keeps it)
            {
                uint64_t len = made[g].code.size(), vl = 1;
                while (len >>= 7) ++vl;
                const size_t left = groups[g].size() - members.size();
                progress("group " + std::to_string(g + 1) + ": " + std::to_string(members.size()) + " files from " + files[members.front()]->path + " to " +
                         files[members.back()]->path + ", " + std::to_string(made[g].total) + " bytes: mixed together " +
                         std::to_string(made[g].code.size() + vl) + ", apart " + std::to_string(made[g].apart) + (made[g].kept ? "; taken" : "; apart taken") +
                         (left ? " (" + std::to_string(left) + " file(s) mixed alone as pictures or by the rope left out: smaller so)" : ""));
            }
            if (!made[g].kept) continue;
            for (size_t k = 0; k < members.size(); ++k)
            {
                const size_t i = members[k];
                files[i]->way = k == 0 ? "mixt " + made[g].params + " T" + std::to_string(made[g].total) : "mixn";
                rope_codes[i].clear();
                rope_params[i] = RopeParams{};
                piece_z[i].clear();
            }
            rope_codes[members[0]] = std::move(made[g].code);
            ++r.mix_groups;
            r.mix_group_files += members.size();
            r.mix_group_bytes += made[g].total;
            r.mix_group_apart += made[g].apart;
        }
        if (r.mix_groups) m.roped = true;
    }
    // The files mixed (alone, or together in groups) weighed again against the stream the files
    // carried as they are share: each way was chosen against LZMA2 of the file or the group alone,
    // but in the shared stream a file costs only what the others have not already said. Where the
    // stream with them, by LZMA2's estimate, is smaller than the stream without them and their codes,
    // they are carried as they are. Weighed twice: the files that are not pictures, then the pictures
    // (which have models of their own, so are likelier kept). Silesia's mozilla taken apart (525
    // files, most of them programs that share code; 1 November 2026): 13,794,627 bytes with the
    // groups, 13,530,583 with them weighed so (all but its 6 pictures carried as they are); whole,
    // 13,376,239. Sieve's docs/, tools/ and Images/Sieve came out the same either way, their mixing
    // kept.
    weigh_against_stream({0, 1, 2});

    std::vector<uint8_t> premixed;
    std::string premixed_params;
    if (mix_stream_on && !prioritise_decoding() && !stop_requested())
    {
        std::vector<char> join(files.size(), 0);
        uint64_t apart = 0;
        for (size_t i = 0; i < files.size(); ++i)
        {
            const std::string& w = files[i]->way;
            // (not a program mixed through the x86 filter: the stream's mixing has no filter)
            if ((w.rfind("mix2 ", 0) == 0 || w.rfind("mix3 ", 0) == 0 || w.rfind("mix4 ", 0) == 0) && w.find(" I") == std::string::npos &&
                !(w.size() >= 2 && w.compare(w.size() - 2, 2, " X") == 0))
            {
                join[i] = 1;
                uint64_t len = rope_codes[i].size(), vl = 1;
                while (len >>= 7) ++vl;
                apart += rope_codes[i].size() + vl;
            }
        }
        // The stream as it would be built below (every file carried as it is and the pieces LZMA2
        // takes, in order, then the masks), with or without them.
        auto stream_of = [&](bool with) {
            std::vector<uint8_t> out;
            for (size_t i = 0; i < files.size(); ++i)
                if (files[i]->way == "raw" || (with && join[i])) out.insert(out.end(), bytes[i].begin(), bytes[i].end());
                else if (files[i]->way.rfind("pieces ", 0) == 0) out.insert(out.end(), piece_z[i].begin(), piece_z[i].end());
            for (size_t i = 0; i < files.size(); ++i)
                if (derived[i]) out.insert(out.end(), masks[i].begin(), masks[i].end());
            return out;
        };
        const bool every = rope_search_every_wave();
        if (apart && !mix_groups_on) // (v30's groups take their place)
        {
            const std::vector<uint8_t> together = stream_of(true);
            if (every || together.size() <= (size_t(16) << 20))
            {
                const timings::Scope t("pack.mix_together");
                progress("the files mixed one by one, mixed together");
                const std::vector<uint8_t> without = stream_of(false);
                const uint64_t without_cost = without.empty() ? 0 : estimate(without);
                // The word list where the stream's start is text and it makes that start smaller.
                const size_t sn = std::min<size_t>(together.size(), size_t(256) << 10);
                const std::span<const uint8_t> start(together.data(), sn);
                const MixDictionary* words = nullptr;
                if (text_like(start) && mix_words())
                    try
                    {
                        const MixDictionary& list = mix_words()(word_key);
                        if (mix4_code(start, mix4_for(sn, 0, 1, word_size, by_use_on), &list).size() < mix4_code(start, mix4_for(sn)).size())
                            words = &list;
                    }
                    catch (const std::exception&)
                    {
                        // (no word list here: without it)
                    }
                Mix4Params base = mix4_for(together.size(), 0, 1, words ? word_size : 0, words && by_use_on);
                base.primer = primer_for(start, words);
                const Mix4Params mp = with_ways(base, together, words);
                std::vector<uint8_t> code = mix4_code(together, mp, words);
                if (code.size() + mp.text().size() + 1 + balanced_floor(without.size()) < apart + without_cost)
                {
                    for (size_t i = 0; i < files.size(); ++i)
                        if (join[i])
                        {
                            files[i]->way = "raw";
                            rope_codes[i].clear();
                            ++r.mixed_together;
                        }
                    premixed = std::move(code);
                    premixed_params = mp.text();
                    r.mixed_together_apart = apart + without_cost;
                }
            }
        }
        // What is mixed, again from the ways (some may now be carried as they are).
        mixed = mixed2 = mixed3 = mixed4 = false;
        m.roped = false;
        for (size_t i = 0; i < files.size(); ++i)
        {
            const std::string& w = files[i]->way;
            mixed = mixed || w.rfind("mix ", 0) == 0 || w.rfind("mix2 ", 0) == 0 || w.rfind("mix3 ", 0) == 0 || w.rfind("mix4 ", 0) == 0;
            mixed2 = mixed2 || w.rfind("mix2 ", 0) == 0;
            mixed3 = mixed3 || w.rfind("mix3 ", 0) == 0;
            mixed4 = mixed4 || w.rfind("mix4 ", 0) == 0;
            m.roped = m.roped || w.rfind("rope ", 0) == 0 || w.rfind("pieces ", 0) == 0 || w.rfind("mix", 0) == 0 || w == "runs";
        }
    }

    // The streams: the programs; then every file carried as it is, and then the masks, in order.
    // (v34, 11 November 2026: with two programs or more, the x86 filter restarted at each one,
    // from its own start, so a program and a copy of it changed in a few places stay alike for LZMA2;
    // over the whole stream, each call's address counts from the stream's start, and the copy's all
    // differ. Two 200,000-byte programs, one with 10 bytes changed: 45,348 bytes as one stream,
    // 35,246 restarted at each; two builds of sieve-install three days apart: 4,054,294 and
    // 3,994,999. results/x86-restart-2026-11-11.md.)
    const size_t programs = size_t(std::count_if(files.begin(), files.end(), [](const ManifestEntry* f) { return f->way == "x86"; }));
    const bool x86_each = v34_asked && binary && programs >= 2;
    std::vector<uint8_t> x86, plain;
    for (size_t i = 0; i < files.size(); ++i)
        if (files[i]->way == "x86")
        {
            const size_t at = x86.size();
            x86.insert(x86.end(), bytes[i].begin(), bytes[i].end());
            if (x86_each)
            {
                UInt32 state = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
                z7_BranchConvSt_X86_Enc(x86.data() + at, bytes[i].size(), 0, &state);
            }
            ++r.x86;
            r.x86_bytes += bytes[i].size();
        }
        else if (files[i]->way == "raw")
        {
            plain.insert(plain.end(), bytes[i].begin(), bytes[i].end());
            ++r.raw;
            r.raw_bytes += bytes[i].size();
        }
        else if (files[i]->way.rfind("pieces ", 0) == 0) plain.insert(plain.end(), piece_z[i].begin(), piece_z[i].end()); // v13: its LZMA2 pieces, at its turn
        else if (is_delta[i]) plain.insert(plain.end(), delta_scripts[i].begin(), delta_scripts[i].end()); // v32: its script, at its turn
    for (size_t i = 0; i < files.size(); ++i)
        if (derived[i])
        {
            plain.insert(plain.end(), masks[i].begin(), masks[i].end());
            ++r.derived;
            r.derived_bytes += bytes[i].size();
            r.mask_bytes += masks[i].size();
            r.derivations.emplace_back(files[i]->path, files[base[i]]->path);
        }
    // v8: the rope stream, each code's length then the code, in the listing's order.
    m.rope_carried.clear();
    uint64_t mix_lengths = 0; // v24: the bytes of mixing's codes' lengths, in the rope stream
    for (size_t i = 0; i < files.size(); ++i)
        if (files[i]->way.rfind("rope ", 0) == 0 || files[i]->way.rfind("pieces ", 0) == 0 || files[i]->way.rfind("mix ", 0) == 0 ||
            files[i]->way.rfind("mix2 ", 0) == 0 || files[i]->way.rfind("mix3 ", 0) == 0 || files[i]->way.rfind("mix4 ", 0) == 0 ||
            files[i]->way.rfind("mixt ", 0) == 0 || files[i]->way == "runs")
        {
            uint64_t len = rope_codes[i].size();
            while (len >= 0x80)
            {
                m.rope_carried.push_back(uint8_t(len | 0x80));
                len >>= 7;
            }
            m.rope_carried.push_back(uint8_t(len));
            m.rope_carried.insert(m.rope_carried.end(), rope_codes[i].begin(), rope_codes[i].end());
            if (files[i]->way.rfind("mixt ", 0) == 0)
            {
                r.mix_group_code += rope_codes[i].size(); // v30: a group's code
                r.mix_carried += rope_codes[i].size();
                for (uint64_t n = rope_codes[i].size(); n; n >>= 7) ++mix_lengths;
                continue;
            }
            if (files[i]->way.rfind("mix ", 0) == 0 || files[i]->way.rfind("mix2 ", 0) == 0 || files[i]->way.rfind("mix3 ", 0) == 0 ||
                files[i]->way.rfind("mix4 ", 0) == 0)
            {
                ++r.mixed; // v24
                if (files[i]->way.rfind("mix2 ", 0) == 0) ++r.mixed2, r.mixed2_pictures += files[i]->way.find(" I") != std::string::npos; // v26
                if (files[i]->way.rfind("mix3 ", 0) == 0) ++r.mixed3; // v27
                if (files[i]->way.rfind("mix4 ", 0) == 0)
                {
                    ++r.mixed4; // v28
                    r.mixed4_pictures += files[i]->way.find(" I") != std::string::npos;
                    r.mixed4_words += files[i]->way.find(" D") != std::string::npos || files[i]->way.find(" F80") != std::string::npos;
                    r.mixed4_by_use += files[i]->way.find(" F80") != std::string::npos; // (v32)
                }
                r.mix_bytes += bytes[i].size();
                r.mix_carried += rope_codes[i].size();
                for (uint64_t n = rope_codes[i].size(); n; n >>= 7) ++mix_lengths; // its length's varint
                continue;
            }
            ++r.roped;
            r.rope_bytes += bytes[i].size();
        }
    r.rope_carried = m.rope_carried.size() - r.mix_carried - mix_lengths; // (the rope's codes alone)
    r.rope_columns = m.rope_columns;
    r.rope_lines = m.rope_lines;
    r.rope_groups = m.rope_groups;
    m.rope_stream = {m.rope_carried.size(), m.rope_carried.size(), 0};
    // (While a sample is timed for the File Locator's estimate, the dictionary of the whole it stands
    // for: LZMA2 takes longer a byte with a larger one. On the 52 MB recording the estimate came to
    // 8 min 01 s with it, 7 min 15 s without, the run taking 11.5 min; IDEAS §19.97.)
    const uint32_t floor = g_sample_floor.load(std::memory_order_relaxed);
    m.x86 = {0, x86.size(), std::max(dictionary_for(x86.size()), x86.empty() ? 0 : floor)};
    m.lzma2 = {0, plain.size(), std::max(dictionary_for(plain.size()), plain.empty() ? 0 : floor)};
    // v17's packing: LZMA2's settings chosen for each stream (older versions are made as they were).
    const bool tune = gzip && binary;
    // (each program filtered already, where x86_each: the stream's own filter left off)
    std::vector<uint8_t> px = pack_stream(x86, m.x86.dictionary, !x86_each, 9 | LZMA_PRESET_EXTREME, tune, true),
                         pp = pack_stream(plain, m.lzma2.dictionary, false, 9 | LZMA_PRESET_EXTREME, tune, true);
    {
        // (the kept first pass let go, taken or not)
        g_keep_first = false;
        std::lock_guard<std::mutex> lock(g_first_mx);
        g_first_key.clear();
        std::vector<uint8_t>().swap(g_first_code);
    }
    // A force stop before a stream's first pass was done: the x86 stream (never carried as it is)
    // packed at LZMA2's quickest preset, which is not broken off; the lzma2 stream carried as it is
    // where the version allows (below), else the same.
    if (px.empty() && !x86.empty())
    {
        progress("force stopped: the programs packed at LZMA2's quickest");
        px = encode_lzma2(x86, m.x86.dictionary, !x86_each, 0, -1, 0, false);
    }
    const bool pp_abandoned = pp.empty() && !plain.empty();
    if (pp_abandoned && !(trim && m.compact)) pp = encode_lzma2(plain, m.lzma2.dictionary, false, 0, -1, 0, false);
    m.x86.packed = px.size();
    m.lzma2.packed = pp.size();
    m.streams = px;
    // v12: the files carried as they are where LZMA2 makes them no smaller (a PNG, a JPEG, a 7z).
    bool lzma2_as_is = false;
    if (trim && m.compact && !plain.empty() && (pp_abandoned || pp.size() >= plain.size()))
    {
        lzma2_as_is = true;
        m.lzma2 = {plain.size(), plain.size(), 0};
        m.streams.insert(m.streams.end(), plain.begin(), plain.end());
    }
    else
    {
        // v29: the stream mixed by mix-v4 instead, where that is smaller than LZMA2's (or than the
        // stream as it is): by the same test as a file's (4 KiB to 16 MiB; its start mixed at least 3%
        // smaller than LZMA2's estimate of it; Try every way: any size, no test), and for text the
        // start mixed with the word list too, the smaller kept. Not with Prioritise Decoding Speed.
        std::vector<uint8_t> mixed;
        std::string mixed_params;
        const bool every = rope_search_every_wave();
        if (!premixed.empty())
        {
            // (made above, with the files mixed together: kept where it is smaller than LZMA2's)
            if (premixed.size() + premixed_params.size() + 1 < pp.size())
            {
                mixed = std::move(premixed);
                mixed_params = premixed_params;
            }
        }
        else if (mix_stream_on && !prioritise_decoding() && !stop_requested() && !pp_abandoned &&
            (every || (plain.size() >= 4096 && plain.size() <= (size_t(16) << 20))))
        {
            const timings::Scope t("pack.mix_stream");
            progress("the files carried together, mixed");
            const size_t sn = std::min<size_t>(plain.size(), size_t(256) << 10);
            const std::span<const uint8_t> start(plain.data(), sn);
            const MixDictionary* words = nullptr;
            uint64_t ms = mix4_code(start, mix4_for(sn)).size();
            if (text_like(start) && mix_words())
                try
                {
                    const MixDictionary& list = mix_words()(word_key);
                    if (const uint64_t with = mix4_code(start, mix4_for(sn, 0, 1, word_size, by_use_on), &list).size(); with < ms)
                    {
                        ms = with;
                        words = &list;
                    }
                }
                catch (const std::exception&)
                {
                    // (no word list here: without it)
                }
            const uint64_t ls = sn == plain.size() ? pp.size() : estimate(std::vector<uint8_t>(start.begin(), start.end()));
            if (every || ms * 100 < ls * 97)
            {
                Mix4Params base = mix4_for(plain.size(), 0, 1, words ? word_size : 0, words && by_use_on);
                base.primer = primer_for(start, words);
                const Mix4Params mp = with_ways(base, plain, words);
                std::vector<uint8_t> code = mix4_code(plain, mp, words);
                const std::string params = mp.text();
                // (the parameters cost their length and a byte in the head, the dictionary byte 0xFE's place)
                if (code.size() + params.size() + 1 + balanced_floor(plain.size()) < pp.size()) // (Balanced: 4% of it under LZMA2)
                {
                    mixed = std::move(code);
                    mixed_params = params;
                }
            }
        }
        if (!plain.empty())
            progress("the lzma2 stream: " + std::to_string(plain.size()) + " bytes (the files carried as they are, the pieces, the masks): LZMA2 " +
                     std::to_string(pp.size()) + (mixed.empty() ? std::string(", taken") : ", mixed " + std::to_string(mixed.size()) + ", mixed taken"));
        if (!mixed.empty())
        {
            r.stream_mixed = mixed.size();
            r.stream_lzma2 = pp.size();
            r.stream_mixed_params = mixed_params;
            m.lzma2 = {mixed.size(), plain.size(), 0, mixed_params};
            m.streams.insert(m.streams.end(), mixed.begin(), mixed.end());
        }
        else m.streams.insert(m.streams.end(), pp.begin(), pp.end());
    }
    m.contents.clear();
    for (size_t i = 0; i < bytes.size(); ++i) // a remade file's own bytes, not what it holds
    {
        const std::vector<uint8_t>& b = original[i].empty() ? bytes[i] : original[i];
        m.contents.insert(m.contents.end(), b.begin(), b.end());
    }
    m.packed = m.with_contents = true;
    m.with_addresses = false;
    r.packed = m.streams.size();
    // v5: the lines the items use, renumbered, and the tree's SHA-256 over every file.
    // v7 and v8 keep their form with no items too (no lines, an empty items stream): what they
    // leave out and the listing packed help any folder, and the tree's SHA-256 is their check.
    m.items = !used_lines.empty() || m.compact;
    if (m.items)
    {
        std::vector<std::string> renumbered, codings;
        std::vector<uint32_t> widths;
        for (size_t k : used_lines)
        {
            renumbered.push_back(m.lines.at(k));
            if (m.minimal) widths.push_back(m.line_widths.at(k));
            if (m.compact) codings.push_back(coding.at(k));
            if (m.compact && !coding[k].empty()) r.coded_lines.push_back(m.lines[k]);
        }
        m.lines = std::move(renumbered);
        m.line_widths = std::move(widths);
        m.line_codings = std::move(codings);
        r.compact = m.compact;
        if (m.minimal)
        {
            // v6: the places, carried raw or as LZMA2, whichever is smaller.
            const std::vector<uint8_t> places = m.items_stream();
            r.item_places = places.size();
            const uint32_t dict = dictionary_for(places.size());
            std::vector<uint8_t> packed = places.empty() ? std::vector<uint8_t>() : pack_stream(places, dict, false, 9 | LZMA_PRESET_EXTREME, tune);
            if (!places.empty() && packed.size() < places.size())
            {
                m.item_stream = {packed.size(), places.size(), dict};
                m.items_carried = std::move(packed);
            }
            else
            {
                m.item_stream = {places.size(), places.size(), 0};
                m.items_carried = places;
            }
            r.item_carried = m.items_carried.size();
        }
        for (size_t i = 0; i < files.size(); ++i)
            if (item[i])
            {
                if (!item_hashes) files[i]->sha256 = "-";
                ++r.items;
                r.item_bytes += bytes[i].size();
                r.item_text += m.minimal ? files[i]->way.find(' ', 5) : files[i]->way.size();
                if (m.minimal) r.item_raw_places += m.line_widths.at(item_line_of_way(files[i]->way));
            }
        // v7: every file's own SHA-256 left out, as an item's is: the tree's covers them all.
        if (m.compact && !item_hashes)
            for (ManifestEntry* f : files) f->sha256 = "-";
        m.tree = tree_sha256(m);
        // v12, only where it differs from v11: no items line where there are no items, or the
        // lzma2 stream carried as it is.
        if (m.archives) m.pieces = true; // v14 reads v13's ways
        for (const ManifestEntry* f : files) r.remade += !f->remake.empty();
        r.unpacked = m.unpacked.size();
        m.trimmed = trim && m.compact && (lzma2_as_is || m.pieces || (m.item_stream.packed == 0 && m.item_stream.bytes == 0));
        r.pieces_made = m.pieces;
        r.archives_made = m.archives;
        r.remake_gz = m.remake_gz;
        r.more_archives = m.more_archives;
        r.v20 = m.v20;
        r.rope_above = m.rope_above;
        r.trimmed = m.trimmed;
        r.lzma2_as_is = lzma2_as_is;
    }
    else
    {
        m.lines.clear();
        m.line_widths.clear();
        m.line_codings.clear();
        m.minimal = m.compact = m.roped = m.rope_columns = m.rope_lines = m.rope_groups = m.rope_above = false; // no items: v4, as before
    }

    // Where it is no smaller than the files as they are, they are carried so (v3). (Not with items:
    // they are what makes v5 smaller.)
    if (!m.items)
    {
        Manifest plain_m = m;
        plain_m.packed = false;
        plain_m.streams.clear();
        for (ManifestEntry& e : plain_m.entries) e.way.clear();
        if (plain_m.text().size() + plain_m.contents.size() <= m.text().size() + m.streams.size())
        {
            m = std::move(plain_m);
            r.kept_v3 = true;
            if (report) *report = std::move(r);
            return;
        }
    }
    // v7: the listing carried as LZMA2 where that, with the line saying so, is smaller (a listing of
    // many files repeats itself: paths, and the SHA-256 of every copy of a file).
    m.listing_stream = {};
    m.listing_carried.clear();
    m.listing_of.clear();
    // v16: the head in bytes, where everything v15 allows is allowed (never an older version asked for).
    m.binary = binary && m.compact;
    // v20: wherever the head is in bytes at the newest, the body is too (and v20's archives allowed).
    const bool had_v21 = m.v21, had_v22 = m.v22;
    const bool had_v25 = m.v25;
    // v31: some archive made again from its skeleton and its members (only where the newest are made: above).
    // v32: some file as its differences from another, a JPEG as its brunsli form, a
    // PNG re-saved, or mixing with the word list counted by use ("F80": a file's, a group's or the
    // lzma2 stream's parameters).
    // And every .sieve in bytes at the newest is v32, for its smaller head (SPECIFICATIONS v32: the
    // head read by its version byte; a small file's .sieve 9 bytes smaller).
    auto by_use = [](const std::string& w) { return (w.rfind("mix4 ", 0) == 0 || w.rfind("mixt ", 0) == 0) && w.find(" F80") != std::string::npos; };
    m.v32 = m.binary && (v32_head_on || m.lzma2.mixed.find(" F80") != std::string::npos ||
                         std::any_of(m.entries.begin(), m.entries.end(), [&](const ManifestEntry& x) {
                             return x.way.rfind("delta ", 0) == 0 || x.remake.rfind("jbr ", 0) == 0 || x.remake.rfind("pngr ", 0) == 0 || x.remake.rfind("skr ", 0) == 0 || by_use(x.way);
                         }));
    auto ways_in = [](const std::string& w) {
        if (w == "runs" || w.rfind("copy ", 0) == 0) return true; // (v33 draft: runs of one byte, copies)
        for (const char* tag : {"mix4 ", "mixt "})
            if (w.rfind(tag, 0) == 0)
            {
                const size_t t = w.find(" T");
                return match_ways(Mix4Params::parse(tag[3] == 't' ? w.substr(5, t == std::string::npos ? std::string::npos : t - 5) : w.substr(5)));
            }
        return false;
    };
    // v34: a GIF made again from its indices; a program mixed with the x86 instruction model (E1).
    auto e1_in = [](const std::string& w) { return w.rfind("mix4 ", 0) == 0 && Mix4Params::parse(w.substr(5)).instructions; };
    // (and v34 where a skeleton's member, not a text's spans', is a JPEG as its brunsli form)
    std::unordered_set<std::string> with_skm;
    for (const ManifestEntry& x : m.entries)
        if (x.remake.rfind("skm ", 0) == 0) with_skm.insert(x.path);
    auto skm_jpeg = [&](const ManifestEntry& x) {
        const size_t slash = x.path.rfind('/');
        return x.member && x.remake.rfind("jbr ", 0) == 0 && slash != std::string::npos && with_skm.count(x.path.substr(0, slash));
    };
    m.v34 = m.binary && (x86_each || std::any_of(m.entries.begin(), m.entries.end(), [&](const ManifestEntry& x) {
                return x.remake.rfind("gif ", 0) == 0 || x.remake.rfind("flac ", 0) == 0 || x.remake.rfind("tiff ", 0) == 0 || x.remake.rfind("pcx ", 0) == 0 || x.remake.rfind("pmp ", 0) == 0 || e1_in(x.way) || skm_jpeg(x);
            }));
    m.v33 = m.v34 || (m.binary && ((!m.lzma2.mixed.empty() && match_ways(Mix4Params::parse(m.lzma2.mixed))) ||
                         std::any_of(m.entries.begin(), m.entries.end(), [&](const ManifestEntry& x) { return ways_in(x.way) || x.remake.rfind("spn ", 0) == 0; })));
    m.v32 = m.v32 || m.v33;
    m.v31 = m.v32 || (m.binary && std::any_of(m.entries.begin(), m.entries.end(), [](const ManifestEntry& x) { return x.remake.rfind("skm ", 0) == 0; }));
    m.v30 = r.mix_groups > 0 || m.v31;        // (groups only where the newest instructions are made: above)
    m.v29 = !m.lzma2.mixed.empty() || m.v30;  // (the stream mixed only where the newest instructions are made: above)
    m.v28 = mixed4 || m.v29;                  // (mix-v4 only where the newest instructions are made: above)
    m.v27 = mixed3 || m.v28;                  // (mix-v3 only where the newest instructions are made: above)
    m.v26 = mixed2 || m.v27;                  // (mix-v2 only where the newest instructions are made: above)
    m.v25 = (had_v25 && m.binary) || m.v26;   // (a PNG's skeleton only where the newest instructions are made: above)
    m.v24 = mixed || m.v25;                   // (and mixing tried only there too)
    m.v23 = rope_triangle || m.v24; // (rope-wave-v6 is searched only where the newest instructions are made: above)
    if (m.v23 && !m.binary) throw std::logic_error("a rope-wave-v6 way in instructions not in bytes");
    m.v20 = m.v20 || (m.binary && gzip && v20_on);
    m.v21 = had_v21 && m.binary; // (v21 only in bytes, where a deflate is made again)
    m.v22 = (had_v22 && m.binary) || m.v23; // (v22 too, where a RAR is to be made again by rar; v23 is v22 and more)
    if (m.v23) m.v21 = m.v20 = true;
    if (m.v20) m.more_archives = m.remake_gz = true;
    r.v20 = m.v20;
    r.v21 = m.v21;
    r.v22 = m.v22;
    r.v23 = m.v23;
    r.v24 = m.v24;
    r.v25 = m.v25;
    r.v26 = m.v26;
    r.v27 = m.v27;
    r.v28 = m.v28;
    r.v29 = m.v29;
    r.v30 = m.v30;
    r.v31 = m.v31;
    r.v32 = m.v32;
    r.v33 = m.v33;
    r.v34 = m.v34;
    // (An archive's members only: a text's spans are members too, said on their own line.)
    std::unordered_set<std::string> archives_made;
    for (const ManifestEntry& x : m.entries)
        if (x.remake.rfind("skm ", 0) == 0) archives_made.insert(x.path);
    r.member_archives = archives_made.size();
    for (const ManifestEntry& x : m.entries)
        if (x.member)
            if (const size_t slash = x.path.rfind('/'); slash != std::string::npos && archives_made.count(x.path.substr(0, slash))) ++r.members;
    r.rope_v6 = rope_triangle;
    r.rar_said = rar_said;
    for (const auto& u : m.unpacked) r.rar_remade += !u.program.empty();
    if (m.binary)
    {
        r.head_text = m.text().size();
        const std::string text = listing_body(m);
        // v20: the body in bytes, or as text where that comes out smaller after all (head flag 128),
        // each packed by LZMA2 where that is smaller; the smallest kept.
        std::string body = text;
        if (m.v20)
        {
            const std::vector<uint8_t> bytes = listing_to_bytes(text, m.v32);
            auto carried = [&](const std::string& b) {
                if (b.empty()) return size_t(1);
                const std::vector<uint8_t> p = pack_stream(std::vector<uint8_t>(b.begin(), b.end()), dictionary_for(b.size()), false, 9 | LZMA_PRESET_EXTREME, tune);
                return std::min(b.size() + 3, p.size() + 12);
            };
            const std::string as_bytes(bytes.begin(), bytes.end());
            m.body_text = carried(text) < carried(as_bytes);
            if (!m.body_text) body = as_bytes;
        }
        const uint32_t dict = dictionary_for(body.size());
        std::vector<uint8_t> packed = body.empty() ? std::vector<uint8_t>() : pack_stream(std::vector<uint8_t>(body.begin(), body.end()), dict, false, 9 | LZMA_PRESET_EXTREME, tune);
        if (!body.empty() && packed.size() + 12 < body.size())
        {
            m.listing_stream = {packed.size(), body.size(), dict};
            m.listing_carried = std::move(packed);
            m.listing_of = text;
            r.listing = body.size();
            r.listing_carried = m.listing_carried.size();
        }
        r.binary = true;
    }
    else if (m.compact)
    {
        const std::string t = m.text();
        const std::vector<uint8_t> listing(t.begin() + std::ptrdiff_t(t.find('\n') + 1), t.end());
        const uint32_t dict = dictionary_for(listing.size());
        std::vector<uint8_t> packed = pack_stream(listing, dict, false, 9 | LZMA_PRESET_EXTREME, tune);
        const std::string line = "listing " + std::to_string(packed.size()) + " " + std::to_string(listing.size()) + " " + std::to_string(dict) + "\n";
        if (line.size() + packed.size() < listing.size())
        {
            m.listing_stream = {packed.size(), listing.size(), dict};
            m.listing_carried = std::move(packed);
            m.listing_of = t;
            r.listing = listing.size();
            r.listing_carried = line.size() + m.listing_carried.size();
        }
    }
    // Read back before it is used (read_back, above, once this function's buffers are let go).
    if (report) *report = std::move(r);
}
} // namespace

std::string pack_report_text(const PackReport& r, uint64_t original)
{
    std::ostringstream o;
    if (r.kept_v3)
    {
        o << "packed    not: packing would not make it smaller, so its files are carried as they are (sieve-manifest-v3)\n";
        return o.str();
    }
    auto pct = [&](uint64_t v) {
        char b[32];
        std::snprintf(b, sizeof b, "%.2f%%", original ? 100.0 * double(v) / double(original) : 100.0);
        return std::string(b);
    };
    if (r.compact)
    {
        const char* version = r.v34 ? kGifManifestVersion : r.v33 ? kMatchWaysManifestVersion : r.v32 ? kDeltaManifestVersion : r.v31 ? kSkeletonMembersManifestVersion : r.v30 ? kMixGroupsManifestVersion : r.v29 ? kMixedStreamManifestVersion : r.v28 ? kMix4ManifestVersion : r.v27 ? kMix3ManifestVersion : r.v26 ? kMix2ManifestVersion : r.v25 ? kPngManifestVersion : r.v24 ? kMixManifestVersion : r.v23 ? kRopeTriangleManifestVersion : r.v22 ? kRarManifestVersion : r.v21 ? kDeflateManifestVersion : r.v20 ? kNewestArchivesManifestVersion : r.more_archives ? kMoreArchivesManifestVersion : r.remake_gz ? kGzipManifestVersion : r.binary ? kBinaryManifestVersion : r.rope_above ? kRopeAboveManifestVersion : r.archives_made ? kArchivesManifestVersion : r.pieces_made ? kPiecesManifestVersion : r.trimmed ? kTrimmedManifestVersion : r.rope_groups ? kRopeGroupsManifestVersion : r.rope_lines ? kRopeLinesManifestVersion : r.rope_columns ? kRopeColumnsManifestVersion
                            : r.roped ? kRopeManifestVersion : kCompactManifestVersion;
        if (r.items)
        {
            o << "items     " << r.items << " file(s) carried as items of Sieve's lines (" << r.item_bytes << " bytes, as " << r.item_places
              << " bytes of places";
            if (!r.coded_lines.empty())
                o << " (" << r.item_raw_places << " raw; " << kCodedPlaces << " on " << r.coded_lines.size() << " line(s))";
            o << ", carried in " << r.item_carried << "; " << version << ", made again on installing)\n";
        }
        else o << "items     none; " << version << "\n";
        if (r.listing_carried) o << "listing   " << r.listing << " bytes, carried as LZMA2 in " << r.listing_carried << "\n";
        if (r.binary)
            o << "head      " << r.head_bytes << " bytes in bytes, the listing " << r.head_text << " as text (" << (r.v34 ? kGifManifestVersion : r.v33 ? kMatchWaysManifestVersion : r.v32 ? kDeltaManifestVersion : r.v31 ? kSkeletonMembersManifestVersion : r.v30 ? kMixGroupsManifestVersion : r.v29 ? kMixedStreamManifestVersion : r.v28 ? kMix4ManifestVersion : r.v27 ? kMix3ManifestVersion : r.v26 ? kMix2ManifestVersion : r.v25 ? kPngManifestVersion : r.v24 ? kMixManifestVersion : r.v23 ? kRopeTriangleManifestVersion : r.v22 ? kRarManifestVersion : r.v21 ? kDeflateManifestVersion : r.v20 ? kNewestArchivesManifestVersion : kBinaryManifestVersion)
              << (r.v20 ? "; its body in bytes too" : "") << ")\n";
        if (r.remade) o << "remade    " << r.remade << " archive(s) carried as what they hold, remade exactly on installing (" << version << ")\n";
        if (r.jpegs)
            o << "jpegs     " << r.jpegs << " JPEG(s) carried as their brunsli form, made again byte for byte (" << r.jpeg_bytes << " bytes as "
              << r.jpeg_forms << "; " << kDeltaManifestVersion << ")\n";
        if (r.jpegs_optimised)
            o << "optimised " << r.jpegs_optimised << " of those JPEG(s) installed with tables made for their values, the same pictures (" << r.jpeg_was
              << " bytes as " << r.jpeg_now << "; Archive and Compressed Formats, permanent)\n";
        if (r.pngs_resaved)
            o << "pngs      " << r.pngs_resaved << " PNG(s) installed re-saved at their smallest, the same pictures (" << r.png_bytes << " bytes as "
              << r.png_resaved_bytes << "; Archive and Compressed Formats, permanent; " << kDeltaManifestVersion << ")\n";
        if (r.pdfs_opened)
            o << "pdfs      " << r.pdfs_opened << " PDF(s) carried as their skeletons and what their streams hold, made again exactly on installing\n";
        if (r.mp3s_opened)
            o << "mp3       " << r.mp3s_opened << " MP3(s) carried as packMP3 codes them, made again exactly on installing\n";
        if (r.pcxs_opened)
            o << "pcx       " << r.pcxs_opened << " PCX picture(s) carried as their pixels, made again exactly on installing\n";
        if (r.zlib_opened)
            o << "zlib      " << r.zlib_opened << " file(s) carried with the zlib streams inside them opened (git packs, WOFF fonts, SWF...), made again exactly on installing\n";
        if (r.tiffs_opened)
            o << "tiffs     " << r.tiffs_opened << " TIFF(s) carried as their skeletons and what their strips hold, made again exactly on installing\n";
        if (r.sounds_to_flac || r.flacs_recoded)
            o << "as flac   " << r.sounds_to_flac << " file(s) of sound installed as .flac files of the same samples, " << r.flacs_recoded
              << " FLAC file(s) re-coded (Sound as FLAC), " << r.sound_flac_was << " bytes as they were, " << r.sound_flac_now << " as FLAC\n";
        if (r.lossless_need_ffmpeg)
            o << "as flac   " << r.lossless_need_ffmpeg << " WavPack, Monkey's Audio, TTA or ALAC file(s) left as they are: Sound as FLAC reads them through ffmpeg, which was not found (link ffmpeg in the hallway's Settings, or give --ffmpeg PATH)\n";
        if (r.wavs_opened)
            o << "sound     " << r.wavs_opened << " file(s) of sound (WAV, AIFF, RF64, Wave64, .au, CAF), " << r.wav_bytes << " bytes, carried as their samples coded by FLAC, made again exactly on installing ("
              << kGifManifestVersion << ")\n";
        if (r.gifs_opened)
            o << "gifs      " << r.gifs_opened << " GIF(s) carried as their frames' colour indices, " << r.gif_frames << " frames, made again exactly on installing ("
              << kGifManifestVersion << ")\n";
        if (r.copies)
            o << "copies    " << r.copies << " file(s) carried as copies of another with the same bytes (" << r.copy_bytes << " bytes; " << kMatchWaysManifestVersion << ")\n";
        if (!r.word_list_missing.empty())
            o << "words     mixing's word list could not be had (" << r.word_list_missing << "): the texts that would have been weighed with it were "
                 "mixed without it, larger (16% on a 20 KB text); Sieve finds its dictionaries folder beside it\n";
        if (r.spans)
            o << "spans     " << r.spans << " text(s) carried with the binary they write out decoded (base64, hex, byte values; " << r.span_bytes << " bytes decoded; " << kMatchWaysManifestVersion << ")\n";
        if (r.deltas)
            o << "deltas    " << r.deltas << " file(s) carried as their differences from another (" << r.delta_bytes << " bytes, as scripts of "
              << r.delta_scripts << " before LZMA2; " << kDeltaManifestVersion << ")\n";
        if (r.member_archives)
            o << "members   " << r.member_archives << " of them made again from their skeleton and their " << r.members
              << " file(s), each carried its own way (" << kSkeletonMembersManifestVersion << ")\n";
        if (r.unpacked)
            o << "unpacked  " << r.unpacked << " archive(s) carried as their contents, not as the archives (Archive and Compressed Formats; " << version
              << ")\n";
        // v22: each RAR the machine's rar was tried on, and what came of it.
        for (const std::string& t : r.rar_said) o << "rar       " << t << "\n";
        if (r.pieces)
            o << "pieces    " << r.pieces << " file(s) cut into pieces: " << r.pieces_lzma2 << " bytes packed by LZMA2, " << r.pieces_rope
              << " pulled tight by the rope (" << kPiecesManifestVersion << ")\n";
        if (r.lzma2_as_is) o << "as is     the files packed by LZMA2 carried as they are instead: it made them no smaller (" << kTrimmedManifestVersion << ")\n";
        if (r.roped)
            o << "rope      " << r.roped << " file(s) pulled tight by " << (r.rope_v6 ? "rope-wave-v1 to v6" : r.rope_above ? "rope-wave-v1 to v5" : r.rope_groups ? "rope-wave-v1 to v4" : r.rope_lines ? "rope-wave-v1 to v3" : r.rope_columns ? "rope-wave-v1 and v2" : "rope-wave-v1") << " (" << r.rope_bytes << " bytes, carried in " << r.rope_carried
              << "; " << version << ")\n";
        if (r.decoding_first)
            o << "decoding  prioritised: mixing not tried on " << r.decoding_first << " file(s) (Prioritise Decoding Speed)\n";
        if (r.mixed)
            o << "mix       " << r.mixed << " file(s) carried by mixing, " << [&] {
                // The one version used, or how many by each (mix-v3's with a word list).
                const size_t v1 = r.mixed - r.mixed2 - r.mixed3 - r.mixed4;
                const std::pair<size_t, std::string> by[] = {{v1, kMixVersion}, {r.mixed2, kMix2Version}, {r.mixed3, std::string(kMix3Version) + " (with a word list)"},
                                                             {r.mixed4, kMix4Version}};
                std::string t;
                for (const auto& [n, name] : by)
                    if (n) t += (t.empty() ? "" : ", ") + (n == r.mixed ? name : std::to_string(n) + " by " + name);
                return t;
            }()
              << (r.mixed2_pictures + r.mixed4_pictures ? ", " + std::to_string(r.mixed2_pictures + r.mixed4_pictures) + " as picture(s)" : std::string())
              << (r.mixed4_words ? ", " + std::to_string(r.mixed4_words) + " with a word list" : std::string())
              << (r.mixed4_by_use ? " (" + std::to_string(r.mixed4_by_use) + " counted by use)" : std::string()) << " (" << r.mix_bytes
              << " bytes, carried in " << r.mix_carried << "; " << version << ")\n";
    }
    else if (r.items && r.item_places)
        o << "items     " << r.items << " file(s) carried as items of Sieve's lines (" << r.item_bytes << " bytes, as " << r.item_places
          << " bytes of places, carried in " << r.item_carried << ", and " << r.item_text
          << " characters of the listing; sieve-manifest-v6, made again on installing)\n";
    else if (r.items)
        o << "items     " << r.items << " file(s) carried as items of Sieve's lines (" << r.item_bytes << " bytes, named in " << r.item_text
          << " characters of the listing; sieve-manifest-v5, made again on installing)\n";
    if (r.mix_groups)
        o << "groups    " << r.mix_group_files << " file(s) mixed together in " << r.mix_groups << " group(s) by " << kMix4Version << " ("
          << r.mix_group_bytes << " bytes, carried in " << r.mix_group_code << "; apart " << r.mix_group_apart << "; " << kMixGroupsManifestVersion << ")\n";
    if (r.v29 && !r.stream_mixed_params.empty())
        o << "stream    the files carried together mixed by " << kMix4Version << " (" << r.stream_mixed_params << "): " << r.stream_mixed << " bytes, LZMA2's "
          << r.stream_lzma2
          << (r.mixed_together ? "; " + std::to_string(r.mixed_together) + " of them mixed together rather than one by one (" +
                                     std::to_string(r.mixed_together_apart) + " bytes apart)"
                               : std::string())
          << " (sieve-manifest-v29)\n";
    if (r.unmixed)
        o << "weighed   " << r.unmixed << " file(s) mixed carried as they are instead, smaller in the stream they share (" << r.unmixed_stream
          << " bytes by LZMA2's estimate, against " << r.unmixed_mixed << " mixed)\n";
    o << "packed    " << r.packed << " bytes (" << pct(r.packed) << " of " << original << "): " << r.x86 << " program(s) in the x86 stream ("
      << r.x86_bytes << " bytes), " << r.raw << " file(s) as they are (" << r.raw_bytes << " bytes), " << r.derived
      << " derived from another's lines (" << r.derived_bytes << " bytes, as " << r.mask_bytes << " bytes of masks)\n";
    for (const auto& [d, b] : r.derivations) o << "          " << d << ": lines of " << b << "\n";
    if (r.plain_weighed)
        o << "plain     the whole set weighed as the plain installer too (every file in one LZMA2 stream): " << r.plain_weighed << " bytes, against "
          << r.plain_newest << (r.plain_kept ? "; the plain installer kept, as smaller\n" : "; the newest kept\n");
    return o.str();
}

// ---- Any archive Sieve reads, extracted (25 October 2026): the right-click menu's Extract on an
// archive, as an archiver's. One layer only, as 7-Zip's: a .tar.gz gives its .tar.

namespace {

bool name_ends(const std::string& name, const char* tail)
{
    const size_t n = std::strlen(tail);
    if (name.size() <= n) return false;
    for (size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(name[name.size() - n + i])) != tail[i]) return false;
    return true;
}

// The one file a compressed stream holds: its name without the extension (a .tgz's, .tar), else the
// name with ".out".
std::string stream_inner_name(const std::string& name, std::initializer_list<const char*> exts, std::initializer_list<const char*> tar_exts)
{
    for (const char* t : tar_exts)
        if (name_ends(name, t)) return name.substr(0, name.size() - std::strlen(t)) + ".tar";
    for (const char* t : exts)
        if (name_ends(name, t)) return name.substr(0, name.size() - std::strlen(t));
    return name + ".out";
}

} // namespace

// Every kind extracted, and the names its files go by: the one list, which the right-click menu is
// made from (sieve-install --archive-extensions; context/install_context.bat). A kind added to
// read_any_archive is added here, and the menu takes it up the next time it is set up.
const std::vector<ArchiveKind>& archive_kinds()
{
    static const std::vector<ArchiveKind> kinds = {
        {"7z", {".7z"}},
        {"zip", {".zip", ".zipx"}},
        {"xz", {".xz", ".txz"}},
        {"gz", {".gz", ".tgz"}},
        {"bz2", {".bz2", ".tbz2", ".tbz"}},
        {"zst", {".zst", ".tzst"}},
        {"lz4", {".lz4", ".tlz4"}},
        {"lz", {".lz", ".tlz"}},
        {"lzma", {".lzma"}},
        {"br", {".br"}},
        {"rar", {".rar"}},
        {"cab", {".cab"}},
        {"iso", {".iso"}},
        {"lha", {".lzh", ".lha"}},
        {"cpio", {".cpio"}},
        {"ar", {".ar", ".deb"}},
        {"warc", {".warc"}},
        {"tar", {".tar"}},
    };
    return kinds;
}

std::optional<AnyArchive> read_any_archive(const std::vector<uint8_t>& b, const std::string& file_name)
{
    std::string name = file_name;
    const size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos) name = name.substr(slash + 1);
    AnyArchive a;
    auto take = [&](std::vector<sieve::install::InMemory>&& all) {
        for (auto& m : all) a.entries.push_back({std::move(m.entry.path), m.entry.dir, std::move(m.bytes)});
    };
    auto one = [&](const char* format, std::optional<std::vector<uint8_t>>&& inner, std::string inner_name) {
        if (!inner) throw std::runtime_error(std::string("it is a damaged ") + format + " stream, or one this cannot read");
        a.format = format;
        a.entries.push_back({std::move(inner_name), false, std::move(*inner)});
    };
    if (sieve::install::is_7z(b))
    {
        a.format = "7z";
        // (read_7z leaves out a top folder; put back, as an archiver's Extract keeps it.)
        const std::string top = sieve::install::list_7z(b).top;
        auto all = sieve::install::read_7z(b);
        if (!top.empty())
        {
            a.entries.push_back({top, true, {}});
            for (auto& m : all) m.entry.path = top + "/" + m.entry.path;
        }
        take(std::move(all));
    }
    else if (b.size() >= 4 && b[0] == 'P' && b[1] == 'K' && ((b[2] == 3 && b[3] == 4) || (b[2] == 5 && b[3] == 6)))
    {
        a.format = "zip";
        if (auto all = zip_entries(b, false)) take(std::move(*all));
        else
        {
            std::string format;
            auto more = libarchive_entries(b, format, &a.links_left_out); // zip64, other methods
            if (!more) throw std::runtime_error("it is a zip this cannot read (encrypted, damaged, or in a method it does not know)");
            take(std::move(*more));
        }
    }
    else if (is_xz(b)) one("xz", xz_inner(b), stream_inner_name(name, {".xz"}, {".txz"}));
    else if (is_gzip(b)) one("gz", gzip_inner(b), stream_inner_name(name, {".gz", ".z"}, {".tgz"}));
    else if (is_bz2(b)) one("bz2", bz2_inner(b), stream_inner_name(name, {".bz2"}, {".tbz2", ".tbz"}));
    else if (is_zstd(b)) one("zst", zstd_inner(b), stream_inner_name(name, {".zst"}, {".tzst"}));
    else if (is_lz4(b)) one("lz4", lz4_inner(b), stream_inner_name(name, {".lz4"}, {".tlz4"}));
    else if (is_lzip(b)) one("lz", liblzma_inner(b, true), stream_inner_name(name, {".lz"}, {".tlz"}));
    else if (name_ends(name, ".lzma") && is_lzma_alone(b)) one("lzma", liblzma_inner(b, false), stream_inner_name(name, {".lzma"}, {}));
    else if (name_ends(name, ".br")) one("br", brotli_inner(b), stream_inner_name(name, {".br"}, {}));
    else
    {
        std::string format;
        auto all = libarchive_entries(b, format, &a.links_left_out);
        if (!all) return std::nullopt;
        a.format = format;
        take(std::move(*all));
    }
    for (const auto& e : a.entries)
        if (!e.dir)
        {
            ++a.files;
            a.bytes += e.bytes.size();
        }
    return a;
}

void leave_out_top_folder(AnyArchive& a, std::string* top_out)
{
    if (a.entries.empty()) return;
    const std::string top = a.entries[0].path.substr(0, a.entries[0].path.find('/'));
    bool one = true, inside = false;
    for (const auto& e : a.entries)
    {
        if (e.path.substr(0, e.path.find('/')) != top || (e.path == top && !e.dir)) one = false;
        if (e.path.size() > top.size()) inside = true;
    }
    if (!one || !inside) return;
    std::vector<AnyArchive::Entry> kept;
    for (auto& e : a.entries)
        if (e.path != top)
        {
            e.path = e.path.substr(top.size() + 1);
            kept.push_back(std::move(e));
        }
    a.entries = std::move(kept);
    if (top_out) *top_out = top;
}

bool unpack_archive(const AnyArchive& a, const std::filesystem::path& dest, bool force,
                    const std::function<void(size_t, size_t, const std::string&)>& progress, const std::atomic<bool>* cancel,
                    const std::set<std::string>* keep)
{
    auto kept = [keep](const std::string& p) { return keep && keep->count(p) != 0; };
    namespace fs = std::filesystem;
    auto path_of = [&](const std::string& p) {
        // (Every reader has refused a name that could leave its folder; checked again here.)
        if (p.empty() || p[0] == '/' || p.find('\\') != std::string::npos || p.find(':') != std::string::npos)
            throw std::runtime_error("the archive has a name that leaves its folder: " + p);
        for (size_t at = 0; at <= p.size();)
        {
            size_t s = p.find('/', at);
            if (s == std::string::npos) s = p.size();
            if (p.compare(at, s - at, "..") == 0 && s - at == 2) throw std::runtime_error("the archive has a name that leaves its folder: " + p);
            at = s + 1;
        }
        return dest / fs::path(std::u8string(p.begin(), p.end()));
    };
    {
        std::vector<std::string> names;
        for (const auto& e : a.entries)
            if (!e.dir) names.push_back(e.path);
        refuse_names_one_ignoring_case(names, dest); // (they would be written one over the other)
        refuse_names_windows_cannot_hold(names);
    }
    if (!force)
        for (const auto& e : a.entries)
            if (!e.dir && !kept(e.path) && fs::exists(path_of(e.path))) throw std::runtime_error("already there (tick Replace to write over it): " + e.path);
    std::vector<fs::path> made_dirs, written;
    auto make_dirs = [&](const fs::path& d) {
        std::vector<fs::path> missing;
        for (fs::path p = d; !p.empty() && !fs::exists(p); p = p.parent_path())
        {
            missing.push_back(p);
            if (p == p.parent_path()) break;
        }
        for (auto it = missing.rbegin(); it != missing.rend(); ++it)
        {
            fs::create_directory(*it);
            made_dirs.push_back(*it);
        }
    };
    auto undo = [&] {
        std::error_code ec;
        for (const fs::path& f : written) fs::remove(f, ec);
        for (auto it = made_dirs.rbegin(); it != made_dirs.rend(); ++it) fs::remove(*it, ec); // only if empty
    };
    size_t done = 0;
    try
    {
        make_dirs(dest);
        for (const auto& e : a.entries)
        {
            if (cancel && *cancel)
            {
                undo();
                return false;
            }
            const fs::path to = path_of(e.path);
            if (e.dir)
            {
                make_dirs(to);
                continue;
            }
            if (kept(e.path)) // (already there, and to stay as it is)
            {
                ++done;
                if (progress) progress(done, size_t(a.files), e.path);
                continue;
            }
            make_dirs(to.parent_path());
            vault::check_bytes(e.bytes, e.path); // nothing the vault withholds is written, whatever it arrives in
            // (A file written over, Replace ticked, is not removed by a cancel or a failure: only what
            // this made, as installing does. Removing it would lose the file outright.)
            const bool existed = fs::exists(to);
            std::ofstream f(to, std::ios::binary | std::ios::trunc);
            if (!f) throw std::runtime_error("cannot write " + e.path);
            if (!existed) written.push_back(to);
            if (!e.bytes.empty()) f.write(reinterpret_cast<const char*>(e.bytes.data()), std::streamsize(e.bytes.size()));
            f.close();
            if (!f) throw std::runtime_error("cannot write " + e.path);
            ++done;
            if (progress) progress(done, size_t(a.files), e.path);
        }
    }
    catch (...)
    {
        undo();
        throw;
    }
    return true;
}

std::vector<uint8_t> carried_dictionaries_block(std::string* said)
{
    // Every file of the dictionaries folder (where dictionaries.tsv is found), in name order, as
    // unpack_dictionaries (locate.cpp) reads them: the word lists mixing takes, the primers, the
    // registry and its notes. Measured, 5 November 2026: the folder's 12 MB, 853,840 bytes by xz
    // -9e (726,396 for the four files mixing reads alone: the near-copies cost little).
    fs::path folder;
    try
    {
        folder = load_registry().folder;
    }
    catch (const std::exception& x)
    {
        if (said) *said = std::string("no dictionaries carried: ") + x.what();
        return {};
    }
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(folder))
    {
        const std::string name = e.path().filename().string();
        // (only what unpack_dictionaries takes: a plain name of 128 bytes at most that Windows can hold)
        if (!e.is_regular_file() || name.empty() || name[0] == '.' || name.size() > 128 ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") != std::string::npos ||
            name_windows_cannot_hold({name}))
            continue;
        files.push_back(e.path());
    }
    // (and no more than it takes: 256 files, a quarter of a GiB; else none carried, and said, rather
    // than a program whose dictionaries every installer refuses. Review, 6 November 2026.)
    if (files.size() > 256)
    {
        if (said) *said = "no dictionaries carried: the folder holds more than 256 files";
        return {};
    }
    std::sort(files.begin(), files.end());
    std::string listing;
    std::vector<uint8_t> bytes;
    for (const fs::path& f : files)
    {
        const std::vector<uint8_t> b = read_file_bytes(f);
        listing += f.filename().string() + "\t" + std::to_string(b.size()) + "\t" + sha256_hex(b) + "\n";
        bytes.insert(bytes.end(), b.begin(), b.end());
    }
    listing += "\n";
    std::vector<uint8_t> all(listing.begin(), listing.end());
    all.insert(all.end(), bytes.begin(), bytes.end());
    if (all.size() > (size_t(256) << 20))
    {
        if (said) *said = "no dictionaries carried: the folder comes to more than 256 MiB";
        return {};
    }
    // (Kept for the run by the listing, every file's name, size and SHA-256: the File Locator writes
    // a program for each folder it saves one for, and the folder's LZMA2 at 9e took seconds each
    // time. Review, 6 November 2026.)
    static std::mutex kept_mx;
    static std::string kept_listing;
    static std::vector<uint8_t> kept;
    std::vector<uint8_t> out;
    {
        std::lock_guard<std::mutex> lock(kept_mx);
        if (!kept.empty() && kept_listing == listing) out = kept;
    }
    if (out.empty())
    {
        const uint32_t dict = dictionary_for(all.size());
        const std::vector<uint8_t> packed = encode_lzma2(all, dict, false, 9 | LZMA_PRESET_EXTREME, -1, 0, false);
        const std::string head = "sieve-dicts-v1 " + std::to_string(all.size()) + " " + std::to_string(dict) + "\n";
        out.assign(head.begin(), head.end());
        out.insert(out.end(), packed.begin(), packed.end());
        std::lock_guard<std::mutex> lock(kept_mx);
        kept_listing = listing, kept = out;
    }
    if (said)
        *said = std::to_string(files.size()) + " files of " + folder.string() + " (" + std::to_string(all.size()) + " bytes), carried in " +
                std::to_string(out.size()) + " bytes";
    return out;
}

} // namespace sieve::cli
