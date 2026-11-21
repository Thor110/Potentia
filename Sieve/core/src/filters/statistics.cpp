// Statistical filters: max-run (text), symbol-entropy (every line), model-information (text).
// All decisions are exact integer comparisons (sieve/intlog.hpp).

#include "sieve/filter.hpp"
#include "sieve/dfa.hpp"
#include "sieve/intlog.hpp"
#include "sieve/plugin.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <vector>

namespace sieve {

namespace {

// ---------------------------------------------------------------- max-run

// Fails if any symbol other than SPACE repeats more than max_run times in a row.
class MaxRun : public Filter
{
public:
    MaxRun(int64_t max_run, int64_t space) : max_(max_run), space_(space) { provenance_ = "max_run=" + std::to_string(max_run); }
    bool passes(std::span<const uint32_t> u) const override
    {
        int64_t run = 0;
        for (size_t i = 0; i < u.size(); ++i)
        {
            run = (i > 0 && u[i] == u[i - 1] && int64_t(u[i]) != space_) ? run + 1 : 1;
            if (run > max_) return false;
        }
        return true;
    }

private:
    int64_t max_, space_;
};

// The same rule as an automaton, so max-run counts, ranks and merges with the other automata
// (the custom filters, not-other-line, not-written): its state is the last symbol and how many
// times in a row it has come (SPACE never counts), and a symbol one past max_run is dead. Only
// when that table would be too large (a huge alphabet or max_run) does it judge instead.
std::optional<Dfa> max_run_dfa(uint32_t base, int64_t max_run, int64_t space)
{
    const uint64_t R = uint64_t(max_run);
    const uint64_t states = 2 + uint64_t(base) * R;
    if (states * base > (uint64_t(1) << 24)) return std::nullopt;
    Dfa d;
    d.base = base;
    d.start = 0;
    d.next.assign(size_t(states) * base, Dfa::kDead);
    d.accept.assign(size_t(states), 1);
    auto at = [&](uint32_t x, uint64_t r) { return int32_t(2 + uint64_t(x) * R + (r - 1)); }; // r = 1..R
    for (uint64_t s = 0; s < states; ++s)
    {
        const bool run_state = s >= 2;
        const uint32_t last = run_state ? uint32_t((s - 2) / R) : 0;
        const uint64_t r = run_state ? (s - 2) % R + 1 : 0;
        for (uint32_t x = 0; x < base; ++x)
        {
            int32_t t;
            if (int64_t(x) == space) t = 1; // SPACE: a run of its own that never counts
            else if (run_state && x == last) t = r + 1 <= R ? at(x, r + 1) : Dfa::kDead;
            else t = at(x, 1);
            d.next[size_t(s) * base + x] = t;
        }
    }
    return minimise(d);
}

// ---------------------------------------------------------------- symbol-entropy

// Shannon entropy of the unit's own symbol frequencies, H = log2 L - (1/L) sum c log2 c, in
// bits per symbol. Exact form: with lg = log2_q16,
//   HL = L lg(L) - sum_c c lg(c)            (H * L in 1/65536 bits; at least 0)
//   passes iff  min * L * 65536 <= 1000 * HL <= max * L * 65536   (min, max in millibits)
//
// Version 2 (IDEAS §2.1, §2.2): min and max are thousandths of the most a unit of the line can
// have, log2 min(base, n), so one setting means the same on every alphabet (v1's millibits suit
// 27 letters only: random letters there have about 4.7 bits, and a page of the whole of Unicode
// may have 10); and on a line with a SPACE, a unit that ends in two or more SPACEs is judged on
// what comes before them, n its length (as words-v2's padding), so padding is not counted as
// text. A unit of padding alone fails.
//   passes iff  min * n * lg(min(base, n)) <= 1000 * HL <= max * n * lg(min(base, n))
class SymbolEntropy : public Filter
{
public:
    SymbolEntropy(int64_t min_mb, int64_t max_mb, uint32_t base, uint32_t length) : SymbolEntropy(min_mb, max_mb, base, length, false, -1) {}
    SymbolEntropy(int64_t min_v, int64_t max_v, uint32_t base, uint32_t length, bool relative, int64_t space)
        : min_(min_v), max_(max_v), base_(base), relative_(relative), space_(space)
    {
        provenance_ = relative ? "min_permille=" + std::to_string(min_v) + " max_permille=" + std::to_string(max_v)
                               : "min_millibits=" + std::to_string(min_v) + " max_millibits=" + std::to_string(max_v);
        if (base != 2 || space >= 0) return; // (with padding, the count of 1s alone does not decide)
        set_table_bytes(binary_rank_bytes(length));
        // Whether it ranks is worked out when a ranker is first asked for, not here: the longest
        // length it ranks at is timed, which takes up to seconds, and a stack that only judges never
        // asks. The time budget and the filter memory are taken now, so the answer is the one the
        // settings at the filter's making give, as before.
        binary_ = true;
        binary_length_ = length;
        budget_ = unit_time_ms();
        memory_ = filter_memory();
    }
    bool passes(std::span<const uint32_t> u) const override
    {
        if (u.empty()) return true;
        if (relative_ && space_ >= 0)
        {
            size_t n = u.size();
            while (n > 0 && int64_t(u[n - 1]) == space_) --n;
            if (u.size() - n >= 2)
            {
                if (n == 0) return false;
                u = u.first(n);
            }
        }
        // Only the multiset of counts matters (the sum in passes_counts does not depend on their
        // order). On a small alphabet, or one not much larger than the unit, the counts go into a
        // table indexed by symbol; on a huge one (the whole of Unicode, say) a sorted copy of the
        // unit is counted run by run instead, so no table of a million entries is cleared per unit.
        // A symbol outside the line's alphabet never comes in a proper unit; if one does, the
        // sorted count handles it exactly as the old map did.
        std::vector<uint64_t> c;
        const bool small = base_ <= 4096 || uint64_t(base_) <= uint64_t(u.size()) * 4;
        if (small && std::all_of(u.begin(), u.end(), [&](uint32_t s) { return s < base_; }))
        {
            std::vector<uint32_t> table(base_, 0);
            for (uint32_t s : u) ++table[s];
            for (uint32_t n : table)
                if (n) c.push_back(n);
        }
        else
        {
            std::vector<uint32_t> sorted(u.begin(), u.end());
            std::sort(sorted.begin(), sorted.end());
            for (size_t i = 0; i < sorted.size();)
            {
                size_t j = i;
                while (j < sorted.size() && sorted[j] == sorted[i]) ++j;
                c.push_back(j - i);
                i = j;
            }
        }
        return passes_counts(c, u.size());
    }
    const Ranker* ranker() const override
    {
        if (!binary_) return nullptr;
        std::call_once(ranker_once_, [&] {
            if (table_bytes() <= memory_ && binary_length_ <= binary_rank_limit(budget_, memory_))
                ranker_ = std::make_unique<BinaryRanker>(*this, binary_length_);
        });
        return ranker_.get();
    }

    // The test itself depends only on how often each symbol occurs.
    bool passes_counts(const std::vector<uint64_t>& counts, uint64_t L) const
    {
        if (L == 0) return true;
        // In 64 bits where every number fits, which is every unit of a line: with L at most 2^32,
        // lg is at most 2^21, so L*lg(L) and the sum of c*lg(c) are at most 2^53 and 1000*HL is
        // below 2^63. The bounds L*scale*min and L*scale*max may not fit, so they are compared by
        // division instead (a*b <= c iff a <= c/b, and c <= a*b iff ceil(c/b) <= a, for b > 0).
        // The integers are those of the BigUint sums below, so the answer is the same.
        if (L <= (uint64_t(1) << 32) && min_ >= 0 && max_ >= 0)
        {
            const uint64_t plus = L * uint64_t(log2_q16(L));
            uint64_t minus = 0;
            bool fits = true;
            for (uint64_t c : counts)
                if (c)
                {
                    if (c > L) { fits = false; break; }
                    minus += c * uint64_t(log2_q16(c));
                    if (minus > plus) break; // (HL is then 0, as below, whatever follows)
                }
            if (fits)
            {
                const uint64_t lhs = (plus >= minus ? plus - minus : 0) * 1000;
                const uint64_t scale = relative_ ? uint64_t(log2_q16(std::min<uint64_t>(base_, L))) : uint64_t(kLogOne);
                const uint64_t ls = L * scale; // (at most 2^53)
                const uint64_t mn = uint64_t(min_), mx = uint64_t(max_);
                const bool above = mn == 0 || ls <= lhs / mn;
                const bool below = mx == 0 ? lhs == 0 : lhs / mx + (lhs % mx != 0 ? 1 : 0) <= ls;
                return above && below;
            }
        }
        // HL = L*lg(L) - sum c*lg(c), in BigUint (never negative in exact arithmetic; floors
        // can make it dip below zero by less than L, so it is clamped).
        BigUint plus = mul(BigUint(L), uint64_t(log2_q16(L))), minus;
        for (uint64_t c : counts)
            if (c) minus += mul(BigUint(c), uint64_t(log2_q16(c)));
        BigUint hl;
        if (plus >= minus)
        {
            hl = plus;
            hl -= minus;
        }
        BigUint lhs = hl;
        lhs.mul_small(1000);
        const uint64_t scale = relative_ ? uint64_t(log2_q16(std::min<uint64_t>(base_, L))) : uint64_t(kLogOne);
        BigUint lo = mul(mul(BigUint(L), scale), uint64_t(min_));
        BigUint hi = mul(mul(BigUint(L), scale), uint64_t(max_));
        return lo <= lhs && lhs <= hi;
    }

private:
    // Two symbols (black-and-white pictures): the entropy depends only on how many 1s a unit
    // has, so the survivors are the units whose count of 1s is in an allowed set K, and
    //   completions(j ones so far, r left) = sum over k in K of C(r, k - j).
    // rank and unrank walk the unit once, keeping C(r, k - j) for every k in K and stepping each
    // to the next position with one small multiply and divide, instead of rebuilding binomial
    // rows at every position. The longest it is offered at follows the time budget (plugin.hpp
    // unit_time_ms): one rank or unrank costs about L^3 (measured here at 0.15 s for 1024 symbols,
    // 1 s for 2048, 7 s for 4096 and 66 s for 8192, against 50 ms allowed), so it is timed at 256
    // and 512 symbols, once for the process, and the length whose rank fits the budget follows.
    // Its memory (the walk's L numbers of up to L bits) must fit the filter memory too.
    static double binary_rank_bytes(uint32_t L) { return (double(L) + 2) * (double(L) / 8.0 + 48.0); }
    static uint32_t binary_rank_limit(double budget, double memory)
    {
        // The time of one rank or unrank at a length, whichever is slower (the quickest of three
        // tries: a scheduler's pause is not the cost), with every count of ones allowed, the slowest.
        auto timed = [](uint32_t L) {
            const SymbolEntropy every(0, 1000000, L);
            const BinaryRanker r(every, L);
            BigUint k = r.count();
            k.divmod_small(3);
            double best = 1e300;
            for (int i = 0; i < 3; ++i) // (the slower of the two: unranking, as a rule)
            {
                const auto t0 = std::chrono::steady_clock::now();
                const auto u = r.unrank(k);
                const auto t1 = std::chrono::steady_clock::now();
                (void)r.rank(u);
                const auto t2 = std::chrono::steady_clock::now();
                best = std::min(best, std::max(std::chrono::duration<double, std::milli>(t1 - t0).count(),
                                               std::chrono::duration<double, std::milli>(t2 - t1).count()));
            }
            return std::max(best, 1e-3);
        };
        // At 256 and 512 symbols: the cost there, and how it grows, at least the cube (the shorter
        // the walk, the more its fixed costs hide how it grows).
        static const std::pair<double, double> cost = [&] {
            const double t256 = timed(256), t512 = timed(512);
            return std::make_pair(t512, std::clamp(std::log2(t512 / t256), 3.0, 4.0));
        }();
        // The length that grows to the budget, then checked there: it grows a little faster still
        // as its numbers outgrow the processor's caches, so where it is over, it is brought in and
        // timed again. Kept for each budget and filter memory, so this is paid once (about the budget's
        // own time).
        static std::mutex mx;
        static std::map<std::pair<double, double>, uint32_t> kept; // by budget and filter memory
        const auto key = std::make_pair(budget, memory);
        {
            std::lock_guard<std::mutex> lock(mx);
            if (const auto it = kept.find(key); it != kept.end()) return it->second;
        }
        // (Never past what the filter memory holds: there memory is the limit, and nothing is timed.)
        double room = 512;
        while (binary_rank_bytes(uint32_t(room * 2)) <= memory && room < 1e7) room *= 2;
        while (binary_rank_bytes(uint32_t(room + 1)) <= memory && room < 1e7) room += std::max(1.0, room / 64);
        double L = 512.0 * std::pow(budget / cost.first, 1.0 / cost.second);
        if (L >= room) L = room;
        else
            for (int i = 0; i < 4 && L > 512; ++i)
            {
                const double t = timed(uint32_t(L));
                if (t <= budget) break;
                L *= std::pow(budget / t, 1.0 / 3.5);
            }
        std::lock_guard<std::mutex> lock(mx);
        return kept.emplace(key, uint32_t(L)).first->second;
    }
    // The probe's own: the rule, with no ranker of its own.
    SymbolEntropy(int64_t min_mb, int64_t max_mb, uint32_t) : min_(min_mb), max_(max_mb) {}
    class BinaryRanker : public Ranker
    {
    public:
        BinaryRanker(const SymbolEntropy& f, uint32_t L) : L_(L), allowed_(L + 1)
        {
            for (uint32_t k = 0; k <= L; ++k) allowed_[k] = f.passes_counts({uint64_t(L - k), uint64_t(k)}, L);
            set_count();
        }
        uint32_t length() const override { return L_; }
        uint32_t base() const override { return 2; }
        State start() const override { return 0; }
        State next(State j, uint32_t c) const override { return c == 0 ? j : c == 1 ? j + 1 : kDead; }
        BigUint completions(State j, uint32_t r) const override
        {
            BigUint total, binom(1); // C(r, m), m = 0, 1, ...
            for (uint32_t m = 0; m <= r; ++m)
            {
                if (j + m <= L_ && allowed_[size_t(j + m)]) total += binom;
                if (m < r)
                {
                    binom.mul_small(r - m);
                    binom.divmod_small(m + 1);
                }
            }
            return total;
        }
        bool alive(State j, uint32_t r) const override
        {
            for (uint64_t k = j; k <= j + r && k <= L_; ++k)
                if (allowed_[size_t(k)]) return true;
            return false;
        }

        BigUint rank(std::span<const uint32_t> unit) const override
        {
            if (unit.size() != L_) throw std::invalid_argument("unit has the wrong length");
            Walk w(*this);
            BigUint k;
            for (uint32_t i = 0; i < L_; ++i)
            {
                if (unit[i] > 1) throw std::invalid_argument("unit is not a survivor");
                if (unit[i] == 1) k += w.sum(); // every survivor with a 0 here comes first
                w.step(unit[i]);
            }
            if (!allowed_[w.ones]) throw std::invalid_argument("unit is not a survivor");
            return k;
        }
        std::vector<uint32_t> unrank(const BigUint& k) const override
        {
            if (k >= count()) throw std::out_of_range("survivor number beyond the count");
            Walk w(*this);
            BigUint rest = k;
            std::vector<uint32_t> out(L_);
            for (uint32_t i = 0; i < L_; ++i)
            {
                const BigUint zeros = w.sum();
                if (rest >= zeros)
                {
                    rest -= zeros;
                    out[i] = 1;
                }
                w.step(out[i]);
            }
            return out;
        }

    private:
        // Before position i, with j ones so far: val[t] = C(r, K[t] - j), r = L - 1 - i (the
        // positions after i), so sum() counts the survivors that put a 0 at position i.
        struct Walk
        {
            explicit Walk(const BinaryRanker& b) : L(b.L_)
            {
                for (uint32_t k = 0; k <= L; ++k)
                    if (b.allowed_[k]) K.push_back(k);
                val.resize(K.size());
                if (L == 0) return;
                BigUint c(1); // C(L - 1, m)
                size_t t = 0;
                for (uint32_t m = 0; m <= L - 1 && t < K.size(); ++m)
                {
                    while (t < K.size() && K[t] < m) ++t;
                    if (t < K.size() && K[t] == m) val[t++] = c;
                    c.mul_small(L - 1 - m);
                    c.divmod_small(m + 1);
                }
            }
            BigUint sum() const
            {
                BigUint s;
                for (const auto& v : val) s += v;
                return s;
            }
            void step(uint32_t d)
            {
                const uint32_t r = L - 1 - i++;
                ones += d;
                if (r == 0) return;
                for (size_t t = 0; t < K.size(); ++t)
                {
                    if (val[t].is_zero()) continue; // zeros stay zero
                    const int64_t m = int64_t(K[t]) - int64_t(ones - d);
                    // d = 0: C(r - 1, m) = C(r, m) (r - m) / r;  d = 1: C(r - 1, m - 1) = C(r, m) m / r
                    val[t].mul_small(uint32_t(d == 0 ? r - m : m));
                    val[t].divmod_small(r);
                }
            }
            uint32_t L, i = 0, ones = 0;
            std::vector<uint32_t> K;
            std::vector<BigUint> val;
        };
        uint32_t L_;
        std::vector<bool> allowed_;
    };

    static BigUint mul(BigUint a, uint64_t b)
    {
        BigUint lo = a, hi = a;
        lo.mul_small(uint32_t(b & 0xFFFFFFFFu));
        hi.mul_small(uint32_t(b >> 32));
        hi <<= 32;
        lo += hi;
        return lo;
    }
    int64_t min_, max_;
    uint32_t base_ = 2;
    bool relative_ = false;
    int64_t space_ = -1;
    // Two symbols: the ranker, made when first asked for (ranker()), under the settings taken at the making.
    bool binary_ = false;
    uint32_t binary_length_ = 0;
    double budget_ = 0, memory_ = 0;
    mutable std::once_flag ranker_once_;
    mutable std::unique_ptr<Ranker> ranker_;
};

// ---------------------------------------------------------------- model-information

// The unit's information under the pinned model: the sum over its symbols of
// 16 - log2(f / 2^16) bits, each term taken as 16*65536 - lg(f) in 1/65536 bits.
//   passes iff  1000 * cost <= max * L * 65536   (max in millibits per symbol)
//
// Version 2 (IDEAS §2.2): a unit that ends in two or more SPACEs is judged on what comes before
// them, n its length, as words-v2's padding: SPACEs cost little under the model, so v1 judged a
// padded page more text-like than its text. A unit of padding alone fails.
//   passes iff  1000 * cost(first n) <= max * n * 65536
class ModelInformation : public Filter
{
public:
    ModelInformation(std::shared_ptr<const CharModel> m, int64_t max_mb, const std::string& id, int64_t space = -1)
        : m_(std::move(m)), max_(max_mb), space_(space)
    {
        provenance_ = "model=" + id + " sha256=" + m_->sha256() + " max_millibits=" + std::to_string(max_mb);
    }
    bool passes(std::span<const uint32_t> u) const override
    {
        static const std::vector<int64_t> lg = [] {
            std::vector<int64_t> t(kModelTotal + 1, 0);
            for (uint32_t x = 1; x <= kModelTotal; ++x) t[x] = log2_q16(x);
            return t;
        }();
        const uint64_t full = uint64_t(kModelTotalBits) << kLogFractionBits;
        if (space_ >= 0)
        {
            size_t n = u.size();
            while (n > 0 && int64_t(u[n - 1]) == space_) --n;
            if (u.size() - n >= 2)
            {
                if (n == 0) return false;
                u = u.first(n);
            }
        }
        uint64_t cost = 0;
        for (size_t i = 0; i < u.size(); ++i)
        {
            const uint32_t* cum = m_->cumulative(u.first(i));
            cost += full - uint64_t(lg[cum[u[i] + 1] - cum[u[i]]]);
        }
        // Both sides fit in 64 bits for any length below 2^32 (max <= 16000 millibits).
        return cost * 1000 <= uint64_t(max_) * u.size() * uint64_t(kLogOne);
    }

private:
    std::shared_ptr<const CharModel> m_;
    int64_t max_, space_;
};

bool is_text(const FilterLine& l) { return l.kind == "text" && l.alphabet != nullptr; }

} // namespace

void add_statistics_filters(std::vector<FilterSpec>& out)
{
    FilterSpec run;
    run.id = "max-run";
    run.title = "max-run";
    run.description = "No letter repeated more than max_run times in a row (English never exceeded 3 in the held-out books).";
    run.params = {{"max_run", "longest run of one letter allowed", FilterParam::Kind::Integer, "3", 1, 1000000, 1, {}}};
    run.applies = is_text;
    run.counts_as = "automaton";
    run.make = [own = run.name()](const FilterLine& l, const FilterValues& v, const FilterResources&) -> std::unique_ptr<Filter> {
        const auto space = l.alphabet->digit_of(U' ');
        const int64_t max_run = param_int(*find_filter(own), v, "max_run"), sp = space ? int64_t(*space) : -1;
        if (auto dfa = max_run_dfa(l.base, max_run, sp)) return make_dfa_filter(std::move(*dfa), l.length, "max_run=" + std::to_string(max_run));
        return std::make_unique<MaxRun>(max_run, sp);
    };
    out.push_back(run);

    FilterSpec ent;
    ent.id = "symbol-entropy";
    ent.retired = true; // judges only (it counts on black and white alone): stops compact
    ent.title = "symbol-entropy";
    ent.description = "Shannon entropy of the unit's own symbol frequencies, in bits per symbol, within [min, max]. "
                      "Separates text from noise on long units (English ~4.1, random letters ~4.7 at length 1000). "
                      "In black and white (at most 1 bit), low values keep mostly-one-colour pictures; can rank (compact) there.";
    ent.params = {{"min_millibits", "lowest entropy allowed, in 1/1000 bits per symbol", FilterParam::Kind::Integer, "0", 0, 32000, 50, {}},
                  {"max_millibits", "highest entropy allowed, in 1/1000 bits per symbol", FilterParam::Kind::Integer, "4400", 0, 32000, 50, {}}};
    // Every line of fixed-length units (the binary line's files have lengths of their own).
    ent.applies = [](const FilterLine& l) { return l.kind != "binary" && l.kind != "models" && l.kind != "ai" && !l.up_to_length; }; // not a mixed-radix model, nor weights, nor units of any length
    ent.make = [own = ent.name()](const FilterLine& l, const FilterValues& v, const FilterResources&) {
        const FilterSpec& s = *find_filter(own);
        return std::make_unique<SymbolEntropy>(param_int(s, v, "min_millibits"), param_int(s, v, "max_millibits"), l.base, l.length);
    };
    ent.replaced_by = "symbol-entropy-v2";
    out.push_back(ent);

    // Version 2 (IDEAS §2.1, §2.2): against each alphabet's own most, and padding not counted.
    // Retired as v1 is (it judges only, but in black and white), so nothing ticks it unasked.
    FilterSpec ent2 = ent;
    ent2.version = 2;
    ent2.replaced_by.clear();
    ent2.description = "Shannon entropy of the unit's own symbol frequencies, within [min, max] thousandths of the most "
                       "a unit of this line can have, log2 min(symbols, length), so one setting means the same on every "
                       "alphabet. On text, trailing SPACE padding (two or more) is not counted. On lower27 pages of 1000, "
                       "English 826 to 877 (Don Quixote), random letters 992 or more; of 100, 700 to 885 and 920 or more. "
                       "In black and white, can rank (compact).";
    ent2.params = {{"min_permille", "lowest entropy allowed, in thousandths of the line's most", FilterParam::Kind::Integer, "0", 0, 1000, 10, {}},
                   {"max_permille", "highest entropy allowed, in thousandths of the line's most", FilterParam::Kind::Integer, "925", 0, 1000, 10, {}}};
    ent2.make = [own = ent2.name()](const FilterLine& l, const FilterValues& v, const FilterResources&) {
        const FilterSpec& s = *find_filter(own);
        std::optional<uint32_t> space;
        if (l.alphabet) space = l.alphabet->digit_of(U' ');
        return std::make_unique<SymbolEntropy>(param_int(s, v, "min_permille"), param_int(s, v, "max_permille"), l.base, l.length, true,
                                               space ? int64_t(*space) : -1);
    };
    out.push_back(ent2);

    FilterSpec info;
    info.id = "model-information";
    info.retired = true; // judges only: stops compact
    info.title = "model-information";
    info.description = "Information content under the pinned frequency model, at most max bits per symbol. "
                       "English ~1.9-4.1, random letters 9 or more.";
    info.params = {{"model", "registered model id (empty: the alphabet's default)", FilterParam::Kind::Text, "", 0, 0, 1, {}},
                   {"max_millibits", "most information allowed, in 1/1000 bits per symbol", FilterParam::Kind::Integer, "5000", 1, 16000, 100, {}}};
    info.applies = is_text;
    info.make = [own = info.name()](const FilterLine& l, const FilterValues& v, const FilterResources& r) {
        const FilterSpec& s = *find_filter(own);
        const std::string id = param_value(s, v, "model");
        auto m = r.model(id, l.symbols_id);
        if (m->base() != l.base) throw std::invalid_argument("model-information: the model has " + std::to_string(m->base()) +
                                                            " symbols, the line has " + std::to_string(l.base));
        return std::make_unique<ModelInformation>(m, param_int(s, v, "max_millibits"), id.empty() ? "default" : id);
    };
    info.replaced_by = "model-information-v2";
    out.push_back(info);

    // Version 2 (IDEAS §2.2): trailing SPACE padding not counted. Retired as v1 is (judges only).
    FilterSpec info2 = info;
    info2.version = 2;
    info2.replaced_by.clear();
    info2.description = "Information content under the pinned frequency model, at most max bits per symbol; trailing "
                        "SPACE padding (two or more) is not counted. English ~1.9-4.1, random letters 9 or more.";
    info2.make = [own = info2.name()](const FilterLine& l, const FilterValues& v, const FilterResources& r) {
        const FilterSpec& s = *find_filter(own);
        const std::string id = param_value(s, v, "model");
        auto m = r.model(id, l.symbols_id);
        if (m->base() != l.base) throw std::invalid_argument("model-information: the model has " + std::to_string(m->base()) +
                                                            " symbols, the line has " + std::to_string(l.base));
        const auto space = l.alphabet->digit_of(U' ');
        return std::make_unique<ModelInformation>(m, param_int(s, v, "max_millibits"), id.empty() ? "default" : id, space ? int64_t(*space) : -1);
    };
    out.push_back(info2);
}

} // namespace sieve
