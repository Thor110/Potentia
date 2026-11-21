#include "sieve/cipher.hpp"

#include "sieve/biguint.hpp"
#include "sieve/hex.hpp"
#include "sieve/space.hpp"
#include "sieve/text.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <vector>

namespace sieve::cipher {

namespace {

[[noreturn]] void bad(const std::string& what) { throw std::invalid_argument("cipher-v1: " + what); }

// A key of whole bytes written in hex, either case, for the layer named `word`.
std::vector<uint8_t> hex_key(const std::string& word, const std::string& arg)
{
    if (arg.empty() || arg.size() % 2) bad(word + " needs a key of whole bytes in hex, not \"" + arg + "\"");
    std::vector<uint8_t> key;
    for (size_t i = 0; i < arg.size(); i += 2)
    {
        const int hi = hex_digit_value(arg[i]), lo = hex_digit_value(arg[i + 1]);
        if (hi < 0 || lo < 0) bad(word + " needs a key in hex, not \"" + arg + "\"");
        key.push_back(uint8_t(hi * 16 + lo));
    }
    return key;
}

Layer parse_layer(const std::string& line)
{
    const size_t sp = line.find(' ');
    const std::string word = line.substr(0, sp), arg = sp == std::string::npos ? std::string() : line.substr(sp + 1);
    Layer l;
    if (word == "reverse")
    {
        if (!arg.empty()) bad("reverse takes no key");
        l.kind = Layer::Kind::Reverse;
    }
    else if (word == "caesar")
    {
        if (arg.empty() || arg.size() > 3 || arg.find_first_not_of("0123456789") != std::string::npos || std::stoi(arg) > 255)
            bad("caesar needs a shift from 0 to 255, not \"" + arg + "\"");
        l.kind = Layer::Kind::Caesar;
        l.key = {uint8_t(std::stoi(arg))};
    }
    else if (word == "xor" || word == "vigenere-hex" || word == "feistel-hex")
    {
        l.key = hex_key(word, arg);
        l.kind = word == "xor" ? Layer::Kind::Xor : word == "vigenere-hex" ? Layer::Kind::Vigenere : Layer::Kind::Feistel;
    }
    else if (word == "vigenere" || word == "feistel")
    {
        if (arg.empty()) bad(word + " needs a key");
        l.kind = word == "vigenere" ? Layer::Kind::Vigenere : Layer::Kind::Feistel;
        l.key.assign(arg.begin(), arg.end());
    }
    else bad("not a layer: \"" + line + "\"");
    return l;
}

// The binary line of n bytes with key K: its scramble is the feistel layer.
Space feistel_space(const Layer& l, size_t n)
{
    return Space("bytes256", 256, uint32_t(n), std::string(l.key.begin(), l.key.end()));
}

void apply(const Layer& l, std::vector<uint8_t>& b, bool forward)
{
    switch (l.kind)
    {
    case Layer::Kind::Reverse: std::reverse(b.begin(), b.end()); break;
    case Layer::Kind::Caesar:
        for (auto& c : b) c = uint8_t(forward ? c + l.key[0] : c - l.key[0]);
        break;
    case Layer::Kind::Xor:
        for (size_t i = 0; i < b.size(); ++i) b[i] ^= l.key[i % l.key.size()];
        break;
    case Layer::Kind::Vigenere:
        for (size_t i = 0; i < b.size(); ++i) b[i] = uint8_t(forward ? b[i] + l.key[i % l.key.size()] : b[i] - l.key[i % l.key.size()]);
        break;
    case Layer::Kind::Feistel:
    {
        if (b.empty()) break;
        if (b.size() > 0xFFFFFFFFu) bad("a file of more than 2^32 - 1 bytes");
        const Space s = feistel_space(l, b.size());
        Space::Digits d(b.begin(), b.end());
        d = forward ? s.scramble(std::move(d)) : s.unscramble(std::move(d));
        for (size_t i = 0; i < b.size(); ++i) b[i] = uint8_t(d[i]);
        break;
    }
    }
}

// English letter frequencies in hundredths of a percent (a 817 means 8.17%), for a to z.
constexpr std::array<int64_t, 26> kLetters = {817, 149, 278, 425, 1270, 223, 202, 609, 697, 15, 77, 403, 241,
                                              675, 751, 193, 10,  599, 633, 906,  276, 98,  236, 15,  197, 7};

int64_t weight(uint8_t c)
{
    if (c == ' ') return 1500;
    if (c >= 'a' && c <= 'z') return kLetters[size_t(c - 'a')];
    if (c >= 'A' && c <= 'Z') return kLetters[size_t(c - 'A')];
    if ((c >= 0x21 && c <= 0x7E) || c == '\n' || c == '\r' || c == '\t') return 100;
    return -1000;
}

} // namespace

std::string Layer::text() const
{
    const std::string h = hex_of(key);
    // A text key is written as text when it reads back the same: printable ASCII, no ';' or '#',
    // and no space at either end (which a recipe line would lose).
    bool plain = !key.empty() && key.front() != ' ' && key.back() != ' ';
    for (const uint8_t c : key)
        if (c < 0x20 || c > 0x7E || c == ';' || c == '#') plain = false;
    switch (kind)
    {
    case Kind::Reverse: return "reverse";
    case Kind::Caesar: return "caesar " + std::to_string(key[0]);
    case Kind::Xor: return "xor " + h;
    case Kind::Vigenere: return plain ? "vigenere " + std::string(key.begin(), key.end()) : "vigenere-hex " + h;
    case Kind::Feistel: return plain ? "feistel " + std::string(key.begin(), key.end()) : "feistel-hex " + h;
    }
    return "reverse";
}

Recipe Recipe::parse(std::string_view text)
{
    Recipe r;
    std::string part;
    bool first = true;
    auto flush = [&] {
        const std::string line = trim(part);
        part.clear();
        if (line.empty() || line[0] == '#') return;
        if (first && line == "sieve-cipher-v1")
        {
            first = false;
            return;
        }
        first = false;
        r.layers.push_back(parse_layer(line));
    };
    for (const char c : text)
        if (c == '\n' || c == ';') flush();
        else part.push_back(c);
    flush();
    if (r.layers.empty()) bad("a recipe needs at least one layer");
    return r;
}

std::string Recipe::text() const
{
    std::string t = "sieve-cipher-v1\n";
    for (const Layer& l : layers) t += l.text() + "\n";
    return t;
}

std::vector<uint8_t> encrypt(const Recipe& r, std::vector<uint8_t> bytes)
{
    for (const Layer& l : r.layers) apply(l, bytes, true);
    return bytes;
}

std::vector<uint8_t> decrypt(const Recipe& r, std::vector<uint8_t> bytes)
{
    for (auto it = r.layers.rbegin(); it != r.layers.rend(); ++it) apply(*it, bytes, false);
    return bytes;
}

int64_t english_score(const std::vector<uint8_t>& bytes)
{
    int64_t s = 0;
    for (const uint8_t c : bytes) s += weight(c);
    return s;
}

std::vector<Guess> break_weak(const std::vector<uint8_t>& cipher, size_t max_key, size_t top)
{
    // The English score is a sum over bytes, so a decryption's score is the sum, over each byte
    // value, of how often it occurs times the weight of what it decrypts to. Each guess is scored
    // from counts of byte values in this way, whatever the input's length, and only the best few
    // are decrypted at the end: the scores, and so the guesses and their order, are the same as
    // decrypting every guess and scoring it.
    std::array<int64_t, 256> w{};
    for (int b = 0; b < 256; ++b) w[size_t(b)] = weight(uint8_t(b));
    using Counts = std::array<uint64_t, 256>;
    // The score of a column of bytes with counts `h` decrypted with key byte k.
    auto scored = [&](const Counts& h, Layer::Kind kind, int k) {
        int64_t s = 0;
        for (int b = 0; b < 256; ++b)
            if (h[size_t(b)])
                s += int64_t(h[size_t(b)]) * w[kind == Layer::Kind::Xor ? size_t(b ^ k) : size_t(uint8_t(b - k))];
        return s;
    };
    std::vector<Guess> all;
    auto add = [&](Layer l, int64_t score) {
        Guess g;
        const int64_t extra = int64_t(l.key.size()) - 1;
        g.recipe.layers.push_back(std::move(l));
        g.score = score;
        g.rank = g.score - kKeyByteCost * extra;
        all.push_back(std::move(g));
    };
    // A key whose bytes repeat with a shorter period is that shorter key, already tried.
    auto repeats = [](const std::vector<uint8_t>& k) {
        for (size_t p = 1; p < k.size(); ++p)
            if (k.size() % p == 0 && std::equal(k.begin() + std::ptrdiff_t(p), k.end(), k.begin())) return true;
        return false;
    };
    Counts whole{};
    for (const uint8_t c : cipher) ++whole[c];
    // (A caesar shift decrypts by taking the shift away, as a one-byte Vigenère key does.)
    for (int k = 0; k < 256; ++k) add(Layer{Layer::Kind::Caesar, {uint8_t(k)}}, scored(whole, Layer::Kind::Vigenere, k));
    for (int k = 0; k < 256; ++k) add(Layer{Layer::Kind::Xor, {uint8_t(k)}}, scored(whole, Layer::Kind::Xor, k));
    // Repeating keys, column by column: each column's byte is the one whose decryption of that
    // column scores best (the lowest byte on a tie). The key's score is the sum of its columns'.
    for (size_t m = 2; m <= max_key && cipher.size() >= 8 * m; ++m)
    {
        std::vector<Counts> cols(m, Counts{});
        for (size_t i = 0; i < cipher.size(); ++i) ++cols[i % m][cipher[i]];
        for (const Layer::Kind kind : {Layer::Kind::Xor, Layer::Kind::Vigenere})
        {
            Layer l{kind, std::vector<uint8_t>(m, 0)};
            int64_t total = 0;
            for (size_t col = 0; col < m; ++col)
            {
                int64_t best = 0;
                bool any = false;
                for (int k = 0; k < 256; ++k)
                {
                    const int64_t s = scored(cols[col], kind, k);
                    if (!any || s > best)
                    {
                        best = s;
                        l.key[col] = uint8_t(k);
                        any = true;
                    }
                }
                total += best;
            }
            if (!repeats(l.key)) add(std::move(l), total);
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const Guess& a, const Guess& b) { return a.rank > b.rank; });
    if (all.size() > top) all.resize(top);
    for (Guess& g : all) g.plain = decrypt(g.recipe, cipher);
    return all;
}

Catalogue catalogue(uint32_t key_bytes, uint32_t depth)
{
    if (key_bytes == 0 || depth == 0) throw std::invalid_argument("the catalogue needs keys of at least one byte and a depth of at least one");
    BigUint keys(0);
    for (uint32_t i = 1; i <= key_bytes; ++i) keys += BigUint::pow(256, i);
    BigUint layer = keys;
    layer.mul_small(3);  // xor, vigenere and feistel
    layer.add_small(257); // reverse and caesar's 256 shifts
    Catalogue c;
    c.key_bytes = key_bytes;
    c.layers = layer.to_decimal();
    c.layer_bits = layer.bit_length();
    BigUint total(0);
    for (uint32_t d = 1; d <= depth; ++d)
    {
        const BigUint r = BigUint::pow(layer, d);
        total += r;
        c.depths.push_back({d, r.to_decimal(), r.bit_length()});
    }
    c.total_bits = total.bit_length();
    return c;
}

std::string short_decimal(const std::string& decimal)
{
    return decimal.size() <= 60 ? decimal : decimal.substr(0, 12) + "... (" + std::to_string(decimal.size()) + " digits)";
}

} // namespace sieve::cipher
