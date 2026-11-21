#include "cli/web_host.hpp"

#include "cli/locate.hpp"
#include "cli/map.hpp"
#include "cli/map_sieve.hpp"
#include "cli/vault.hpp"
#include "sieve/hex.hpp"
#include "sieve/json.hpp"
#include "sieve/text.hpp"

#include <mutex>
#include <memory>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <istream>
#include <map>
#include <ostream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace sieve::cli {

namespace {

constexpr char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// The hash a link states, as hex: 64 hex digits, or an integrity attribute's "sha256-<base64>".
std::string expected_hex(const std::string& expected)
{
    std::string e = expected;
    while (!e.empty() && std::isspace(static_cast<unsigned char>(e.back()))) e.pop_back();
    if (e.rfind("sha256-", 0) == 0)
    {
        const std::vector<uint8_t> d = bytes_of_base64(e.substr(7));
        if (d.size() != 32) throw std::runtime_error("the link's hash is not a SHA-256 (" + std::to_string(d.size()) + " bytes)");
        return sieve::hex_of(d);
    }
    if (e.size() != 64 || !std::all_of(e.begin(), e.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); }))
        throw std::runtime_error("the link states no SHA-256 (64 hex digits, or sha256- and base64), so the file is refused");
    return ascii_lower(e);
}

} // namespace

std::string base64_of(const uint8_t* data, size_t n)
{
    std::string out;
    out.reserve((n + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 3 <= n; i += 3)
    {
        const uint32_t v = uint32_t(data[i]) << 16 | uint32_t(data[i + 1]) << 8 | data[i + 2];
        out += {kB64[v >> 18], kB64[v >> 12 & 63], kB64[v >> 6 & 63], kB64[v & 63]};
    }
    if (n - i == 1)
    {
        const uint32_t v = uint32_t(data[i]) << 16;
        out += {kB64[v >> 18], kB64[v >> 12 & 63], '=', '='};
    }
    else if (n - i == 2)
    {
        const uint32_t v = uint32_t(data[i]) << 16 | uint32_t(data[i + 1]) << 8;
        out += {kB64[v >> 18], kB64[v >> 12 & 63], kB64[v >> 6 & 63], '='};
    }
    return out;
}

std::vector<uint8_t> bytes_of_base64(const std::string& text)
{
    int value[256];
    std::fill(std::begin(value), std::end(value), -1);
    for (int k = 0; k < 64; ++k) value[static_cast<unsigned char>(kB64[k])] = k;
    std::vector<uint8_t> out;
    out.reserve(text.size() / 4 * 3);
    uint32_t acc = 0;
    int bits = 0;
    size_t pad = 0;
    for (const char c : text)
    {
        if (c == '=')
        {
            ++pad;
            continue;
        }
        const int v = value[static_cast<unsigned char>(c)];
        if (v < 0 || pad) throw std::runtime_error("not base64");
        acc = acc << 6 | uint32_t(v);
        bits += 6;
        if (bits >= 8)
        {
            bits -= 8;
            out.push_back(uint8_t(acc >> bits));
        }
    }
    if (pad > 2 || (text.size() % 4 != 0)) throw std::runtime_error("not base64 (its length is not a multiple of 4)");
    return out;
}

std::string media_type_of(const std::string& name)
{
    static const std::map<std::string, std::string> kTypes = {
        {"html", "text/html"},       {"htm", "text/html"},         {"css", "text/css"},          {"js", "text/javascript"},
        {"txt", "text/plain"},       {"md", "text/plain"},         {"json", "application/json"}, {"xml", "application/xml"},
        {"svg", "image/svg+xml"},    {"png", "image/png"},         {"jpg", "image/jpeg"},        {"jpeg", "image/jpeg"},
        {"gif", "image/gif"},        {"webp", "image/webp"},       {"bmp", "image/bmp"},         {"ico", "image/x-icon"},
        {"wav", "audio/wav"},        {"mp3", "audio/mpeg"},        {"ogg", "audio/ogg"},         {"flac", "audio/flac"},
        {"mid", "audio/midi"},       {"mp4", "video/mp4"},         {"webm", "video/webm"},       {"pdf", "application/pdf"},
        {"woff2", "font/woff2"},     {"woff", "font/woff"},        {"zip", "application/zip"},   {"7z", "application/x-7z-compressed"},
    };
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos || name.find('/', dot) != std::string::npos) return "application/octet-stream";
    const auto it = kTypes.find(ascii_lower(name.substr(dot + 1)));
    return it == kTypes.end() ? "application/octet-stream" : it->second;
}

WebOpened web_open(const std::vector<uint8_t>& sieve, const std::string& expected, const std::string& path, uint64_t max_bytes)
{
    // 1. The link's hash, against the instructions as they came: nothing else is looked at first.
    const std::string want = expected_hex(expected);
    const std::string got = sha256_hex(sieve);
    if (got != want) throw std::runtime_error("the .sieve's SHA-256 is " + got + ", not the " + want + " its link states: refused");
    // 2. Read as instructions, and only what the plugin shows. The hash says only that the file is
    // the one the page chose, not that its sizes are honest, so nothing larger than the plugin
    // unpacks is made while it is read (a page could otherwise ask for gigabytes in a few bytes).
    // The .sieve last read, kept by its SHA-256 (checked above): a page in a .sieve of many files
    // asks for each of its pictures from it, one after another, and it is read once, not for each.
    // Kept where its contents are 128 MiB or less; a read that fails is not kept.
    static std::mutex kept_mx;
    static std::string kept_sha;
    static uint64_t kept_max = 0;
    static std::shared_ptr<const Manifest> kept;
    static bool kept_tree_ok = false; // (its files were checked against its tree once: not again)
    std::shared_ptr<const Manifest> read;
    bool tree_ok = false;
    {
        std::lock_guard<std::mutex> lock(kept_mx);
        if (kept && kept_sha == got && kept_max == max_bytes) read = kept, tree_ok = kept_tree_ok;
    }
    if (!read)
    {
        const DecodeLimit limit(max_bytes);
        read = std::make_shared<const Manifest>(manifest_of_installer_raw(sieve));
        std::lock_guard<std::mutex> lock(kept_mx);
        if (read->contents.size() <= (uint64_t(128) << 20)) kept = read, kept_sha = got, kept_max = max_bytes, kept_tree_ok = false;
        else kept.reset();
    }
    const Manifest& m = *read;
    if (!m.graph.empty()) throw std::runtime_error("it is a map (a graph part): open it in the hallway's node graph, not the browser");
    if (!m.lines.empty()) throw std::runtime_error("it carries items of Sieve's lines: install it with Sieve");
    if (!m.unpacked.empty()) throw std::runtime_error("it carries an archive as what it holds, not as the archive: install it with Sieve");
    std::vector<const ManifestEntry*> files;
    std::vector<std::string> folders;
    uint64_t total = 0;
    for (const ManifestEntry& e : m.entries)
    {
        if (e.dir)
        {
            folders.push_back(e.path);
            continue;
        }
        if (!e.remake.empty()) throw std::runtime_error("it remakes an archive (" + e.remake + "): install it with Sieve");
        if (e.way.rfind("item", 0) == 0) throw std::runtime_error("it carries items of Sieve's lines: install it with Sieve");
        files.push_back(&e);
        total += e.size;
    }
    if (files.empty()) throw std::runtime_error("it holds no files");
    if (total > max_bytes)
        throw std::runtime_error("it holds " + std::to_string(total) + " bytes, more than the " + std::to_string(max_bytes) + " the plugin unpacks");
    if (!m.with_contents || m.contents.size() != total) throw std::runtime_error("its contents are not the size its listing gives");
    if (m.items && !tree_ok)
    {
        // Checked once for the .sieve kept above: its contents cannot change while it is kept.
        if (tree_sha256(m) != m.tree) throw std::runtime_error("its files are not the ones its listing names: refused");
        std::lock_guard<std::mutex> lock(kept_mx);
        if (kept == read) kept_tree_ok = true;
    }
    // 3. Each file is its stretch of the contents, in the listing's order, named by its SHA-256 and
    // checked against it here (where the listing gives "-", an items listing's, the tree's above).
    std::vector<uint64_t> starts(files.size(), 0); // (each file's start, once: not summed again for each)
    for (size_t i = 1; i < files.size(); ++i) starts[i] = starts[i - 1] + files[i - 1]->size;
    auto bytes_of = [&](size_t k) {
        const uint64_t at = starts[k];
        std::vector<uint8_t> b(m.contents.begin() + std::ptrdiff_t(at), m.contents.begin() + std::ptrdiff_t(at + files[k]->size));
        const std::string sha = sha256_hex(b);
        const std::string& named = files[k]->sha256;
        if (!m.items && (named.empty() || named == "-" || ascii_lower(named) != sha))
            throw std::runtime_error("its file " + files[k]->path + " is not the one its listing names: refused");
        return std::make_pair(std::move(b), sha);
    };
    WebOpened o;
    o.total = total;
    if (path.empty() && files.size() > 1)
    {
        o.listing = true;
        o.folders = folders;
        for (size_t k = 0; k < files.size(); ++k)
        {
            const auto [b, sha] = bytes_of(k);
            o.files.push_back({files[k]->path, sha, files[k]->size});
        }
        return o;
    }
    size_t k = 0;
    if (!path.empty())
    {
        while (k < files.size() && files[k]->path != path) ++k;
        if (k == files.size()) throw std::runtime_error("it holds no file " + path);
    }
    auto [b, sha] = bytes_of(k);
    const std::string& p = files[k]->path;
    // The vault: nothing it withholds is shown or passed on, the browser included (as installing and
    // extracting check every file they write).
    vault::check_bytes(b, p);
    const size_t slash = p.rfind('/');
    o.file.name = slash == std::string::npos ? p : p.substr(slash + 1);
    o.file.type = media_type_of(o.file.name);
    o.file.sha256 = sha;
    o.file.bytes = std::move(b);
    return o;
}

std::vector<WebFile> web_table(const std::vector<uint8_t>& sieve, const std::string& expected)
{
    const std::string want = expected_hex(expected);
    const std::string got = sha256_hex(sieve);
    if (got != want) throw std::runtime_error("the table's SHA-256 is " + got + ", not the " + want + " expected: refused");
    const DecodeLimit limit(kWebMaxBytes); // (as web_open: a table's sizes are only what it says)
    const Manifest m = manifest_of_installer_raw(sieve);
    if (m.graph.empty()) throw std::runtime_error("it is not a site's table (it has no graph part)");
    const Map map = map_of_instructions(m, "table");
    std::vector<WebFile> files;
    for (const MapNode& n : map.nodes)
        if (!n.folder() && n.kind != MapNode::Held) files.push_back({n.path, ascii_lower(n.sha256), n.size});
    return files;
}

WebDecoded web_decode(const std::vector<uint8_t>& sieve, const std::string& expected, uint64_t max_bytes)
{
    WebOpened o = web_open(sieve, expected, "", max_bytes);
    if (o.listing)
        throw std::runtime_error("it holds " + std::to_string(o.files.size()) + " files: a link names one (ask for one by its path)");
    return std::move(o.file);
}

namespace {

// A message larger than this is read past and refused (`too_big`), the host carrying on: a page can
// link a .sieve of any size, and ending here would fail every other request waiting.
constexpr uint32_t kMaxMessage = uint32_t(64) << 20;

bool read_message(std::istream& in, std::string& text, bool& too_big)
{
    uint8_t len[4];
    too_big = false;
    if (!in.read(reinterpret_cast<char*>(len), 4)) return false;
    uint32_t n = 0;
    std::memcpy(&n, len, 4); // this machine's byte order, as native messaging sends it
    if (n > kMaxMessage)
    {
        too_big = true;
        text.clear();
        return bool(in.ignore(std::streamsize(n)));
    }
    text.assign(n, '\0');
    return bool(in.read(text.data(), std::streamsize(n)));
}

void write_message(std::ostream& out, const json::Value& v)
{
    const std::string text = json::write(v);
    const uint32_t n = uint32_t(text.size());
    char len[4];
    std::memcpy(len, &n, 4);
    out.write(len, 4);
    out.write(text.data(), std::streamsize(text.size()));
    out.flush();
}

json::Value num(uint64_t n) { return json::Value::make_number(std::to_string(n)); }

// A string for the browser, as well-formed UTF-8: each byte that does not begin a well-formed
// sequence becomes U+FFFD. Names and messages can carry a .sieve's own bytes, and a browser that is
// handed text that is not UTF-8 closes the connection, failing every request still waiting on it.
json::Value utf8_text(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();)
    {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        bool ok = n && i + n <= s.size();
        uint32_t v = n == 1 ? c : n == 2 ? c & 31u : n == 3 ? c & 15u : c & 7u;
        for (size_t k = 1; ok && k < n; ++k)
        {
            const unsigned char d = static_cast<unsigned char>(s[i + k]);
            ok = (d >> 6) == 2;
            v = v << 6 | (d & 63u);
        }
        ok = ok && !((n == 2 && v < 0x80) || (n == 3 && v < 0x800) || (n == 4 && v < 0x10000) || v > 0x10FFFF || (v >= 0xD800 && v < 0xE000));
        if (ok)
        {
            out.append(s, i, n);
            i += n;
        }
        else
        {
            out += "\xEF\xBF\xBD";
            ++i;
        }
    }
    return json::Value::make_string(std::move(out));
}

// A part is 699,999 bytes, 933,332 characters of base64: under the 1 MB a message to the browser
// may be. Being a whole number of 3-byte groups, the parts' base64 joins as one.
constexpr size_t kPart = 699999;

// Text a request or a .sieve gave, sent back in a reply's head or an error (a name, a path in a
// message): at most 4 KB of it, so no reply is past the 1 MB a message may be (the browser closes
// the connection at that, failing every request waiting).
json::Value short_text(const std::string& s)
{
    constexpr size_t kMax = 4096;
    return utf8_text(s.size() <= kMax ? s : s.substr(0, kMax) + "...");
}

// A reply's head, saying how many parts follow, then `bytes` in those parts (none for none).
void write_in_parts(std::ostream& out, const json::Value& id, std::vector<std::pair<std::string, json::Value>> head, std::string_view bytes)
{
    const size_t parts = (bytes.size() + kPart - 1) / kPart;
    head.emplace_back("parts", num(parts));
    write_message(out, json::Value::make_object(std::move(head)));
    for (size_t k = 0; k < parts; ++k)
    {
        const size_t at = k * kPart, n = std::min(kPart, bytes.size() - at);
        write_message(out, json::Value::make_object({{"id", id}, {"part", num(k)},
                                                     {"data", json::Value::make_string(base64_of(reinterpret_cast<const uint8_t*>(bytes.data()) + at, n))}}));
    }
}

} // namespace

int run_web_host(std::istream& in, std::ostream& out, const std::string& version, uint64_t max_bytes)
{
    std::string text;
    bool too_big = false;
    while (read_message(in, text, too_big))
    {
        json::Value id = num(0);
        try
        {
            if (too_big) throw std::runtime_error("a message of more than 64 MiB: refused");
            const json::Value req = json::parse(text);
            // (Its id is sent back with every reply: a long one, which no extension sends, is not.)
            if (const json::Value* i = req.find("id"); i && json::write(*i).size() <= 64) id = *i;
            const std::string op = req.at("op").string();
            if (op == "hello")
            {
                write_message(out, json::Value::make_object({{"id", id}, {"ok", json::Value::make_bool(true)}, {"sieve", utf8_text(version)}}));
                continue;
            }
            if (op == "table")
            {
                const json::Value* h = req.find("sha256");
                std::vector<json::Value> files;
                for (const WebFile& f : web_table(bytes_of_base64(req.at("data").string()), h ? h->string() : std::string()))
                    files.push_back(json::Value::make_object({{"path", utf8_text(f.path)}, {"sha256", utf8_text(f.sha256)}}));
                // (Its files in parts, as JSON: a site's table can be past the 1 MB a message may be.)
                const std::string body = json::write(json::Value::make_object({{"files", json::Value::make_array(std::move(files))}}));
                write_in_parts(out, id, {{"id", id}, {"ok", json::Value::make_bool(true)}}, body);
                continue;
            }
            if (op != "decode") throw std::runtime_error("no such request: " + op);
            const json::Value* h = req.find("sha256");
            const json::Value* want = req.find("path");
            const std::vector<uint8_t> given = bytes_of_base64(req.at("data").string());
            const auto t0 = std::chrono::steady_clock::now();
            const WebOpened o = web_open(given, h ? h->string() : std::string(), want ? want->string() : std::string(), max_bytes);
            char seconds[32]; // how long checking and decoding took here, for the viewer's readout
            std::snprintf(seconds, sizeof seconds, "%.3f", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            if (o.listing)
            {
                std::vector<json::Value> files, folders;
                for (const WebFile& f : o.files)
                    files.push_back(json::Value::make_object({{"path", utf8_text(f.path)},
                                                              {"size", num(f.size)},
                                                              {"sha256", utf8_text(f.sha256)}}));
                for (const std::string& d : o.folders) folders.push_back(utf8_text(d));
                const json::Value* n = req.find("name");
                // (Its files and folders in parts, as JSON: past about 9,000 files they are more than
                // the 1 MB a message may be.)
                const std::string body = json::write(json::Value::make_object(
                    {{"files", json::Value::make_array(std::move(files))}, {"folders", json::Value::make_array(std::move(folders))}}));
                write_in_parts(out, id,
                               {{"id", id},
                                {"ok", json::Value::make_bool(true)},
                                {"listing", json::Value::make_bool(true)},
                                {"name", short_text(n ? n->string() : std::string())},
                                {"size", num(o.total)},
                                {"seconds", json::Value::make_number(seconds)}},
                               body);
                continue;
            }
            const WebDecoded& d = o.file;
            write_in_parts(out, id,
                           {{"id", id},
                            {"ok", json::Value::make_bool(true)},
                            {"name", short_text(d.name)},
                            {"type", utf8_text(d.type)},
                            {"size", num(d.bytes.size())},
                            {"sha256", utf8_text(d.sha256)},
                            {"seconds", json::Value::make_number(seconds)}},
                           std::string_view(reinterpret_cast<const char*>(d.bytes.data()), d.bytes.size()));
        }
        catch (const std::exception& e)
        {
            write_message(out, json::Value::make_object({{"id", id}, {"ok", json::Value::make_bool(false)}, {"error", short_text(e.what())}}));
        }
    }
    return 0;
}

} // namespace sieve::cli
