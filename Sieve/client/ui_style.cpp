// How the windows, boxes and buttons are drawn (ui_style.hpp).
#include "ui_style.hpp"

#include "cli/dictionaries.hpp"
#include "sieve/paths.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace hallway {

namespace fs = std::filesystem;

namespace {
UiStyle g_style;
std::string g_name = "classic";
fs::path g_file;
fs::file_time_type g_written{};
Uint64 g_looked = 0;

std::string trimmed(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::optional<SDL_Color> colour_of(const std::string& v)
{
    if (v.size() != 7 || v[0] != '#' || v.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) return std::nullopt;
    const unsigned long n = std::stoul(v.substr(1), nullptr, 16);
    return SDL_Color{Uint8(n >> 16), Uint8(n >> 8), Uint8(n), 255};
}

void number(const std::string& v, int lo, int hi, int& out)
{
    if (!v.empty() && v.size() <= 4 && v.find_first_not_of("0123456789") == std::string::npos) out = std::clamp(std::stoi(v), lo, hi);
}

void read_style()
{
    std::ifstream in(g_file, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    g_style = UiStyle::parse(s.str());
}

// How far in from the box's side its edge is, `y` pixels from the top or the bottom, for corners of `r`.
float inset(UiStyle::Corner c, float r, float y)
{
    if (c == UiStyle::Corner::Square || y >= r) return 0;
    if (c == UiStyle::Corner::Cut) return r - y;
    const float d = r - y - 0.5f;
    return r - std::sqrt(std::max(0.0f, r * r - d * d));
}
} // namespace

UiStyle UiStyle::parse(const std::string& text)
{
    UiStyle s;
    std::istringstream in(text);
    std::string l;
    while (std::getline(in, l))
    {
        l = trimmed(l);
        const size_t eq = l.find('=');
        if (l.empty() || l[0] == ';' || l[0] == '#' || l[0] == '[' || eq == std::string::npos) continue;
        const std::string key = trimmed(l.substr(0, eq)), v = trimmed(l.substr(eq + 1));
        if (key == "name" && !v.empty()) s.title = v.substr(0, 40);
        else if (key == "corner") s.corner = v == "cut" ? Corner::Cut : v == "round" ? Corner::Round : Corner::Square;
        else if (key == "radius") number(v, 0, 40, s.radius);
        else if (key == "line") number(v, 1, 6, s.line);
        else if (key == "fill") number(v, 0, 300, s.fill);
        else if (key == "ink") s.ink = colour_of(v);
        else if (key == "text") s.text = colour_of(v);
        else if (key == "quiet") s.quiet = colour_of(v);
        else if (key == "ground") s.ground = colour_of(v);
    }
    return s;
}

void set_ui_style(const std::string& name)
{
    g_name = name;
    g_style = UiStyle{};
    g_file.clear();
    std::error_code ec;
    if (name == "classic") return;
    const fs::path file = sieve::cli::find_data_folder("styles") / sieve::from_u8(name + ".ini");
    if (!fs::is_regular_file(file, ec)) return; // (a style no longer there: classic)
    g_file = file;
    g_written = fs::last_write_time(file, ec);
    read_style();
}

const std::string& ui_style_name() { return g_name; }
const UiStyle& ui_style() { return g_style; }

std::vector<std::string> ui_styles()
{
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(sieve::cli::find_data_folder("styles"), ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".ini" && it->path().stem() != "classic") out.push_back(sieve::u8(it->path().stem()));
    std::sort(out.begin(), out.end());
    out.insert(out.begin(), "classic");
    return out;
}

void ui_style_poll()
{
    const Uint64 now = SDL_GetTicks();
    if (g_file.empty() || now - g_looked < 500) return;
    g_looked = now;
    std::error_code ec;
    const auto t = fs::last_write_time(g_file, ec);
    if (ec || t == g_written) return;
    g_written = t;
    read_style();
}

namespace {
// A shaped box is drawn row by row, so it stands on whole pixels: between two, its rows would overlap.
SDL_FRect whole(const SDL_FRect& b)
{
    const float x = std::round(b.x), y = std::round(b.y);
    return {x, y, std::round(b.x + b.w) - x, std::round(b.y + b.h) - y};
}
} // namespace

void ui_fill(SDL_Renderer* r, const SDL_FRect* box)
{
    const UiStyle& s = g_style;
    Uint8 cr = 0, cg = 0, cb = 0, ca = 0;
    SDL_GetRenderDrawColor(r, &cr, &cg, &cb, &ca);
    // (a window's own ground, nearly solid already, stays as it is, so what is behind never shows more)
    const bool lighter = s.fill != 100 && ca < 200;
    if (lighter) SDL_SetRenderDrawColor(r, cr, cg, cb, Uint8(std::min(230, int(ca) * s.fill / 100)));
    const float rad = std::min({float(s.radius), box->w / 2, box->h / 2});
    if (s.corner == UiStyle::Corner::Square || rad < 1) SDL_RenderFillRect(r, box);
    else
    {
        const SDL_FRect at = whole(*box);
        box = &at;
        const int n = int(std::min({rad, at.w / 2, at.h / 2}));
        std::vector<SDL_FRect> rows;
        // (a box all corners has no middle, and SDL draws one of no height as a row)
        if (box->h - 2 * float(n) >= 1) rows.push_back({box->x, box->y + float(n), box->w, box->h - 2 * float(n)});
        for (int i = 0; i < n; ++i)
        {
            const float in = std::round(inset(s.corner, rad, float(i)));
            rows.push_back({box->x + in, box->y + float(i), box->w - 2 * in, 1});
            rows.push_back({box->x + in, box->y + box->h - 1 - float(i), box->w - 2 * in, 1});
        }
        SDL_RenderFillRects(r, rows.data(), int(rows.size()));
    }
    if (lighter) SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
}

void ui_frame(SDL_Renderer* r, const SDL_FRect* box)
{
    const UiStyle& s = g_style;
    const float rad = std::min({float(s.radius), box->w / 2, box->h / 2}), line = std::min({float(s.line), box->w / 2, box->h / 2});
    if ((s.corner == UiStyle::Corner::Square || rad < 1) && s.line == 1)
    {
        SDL_RenderRect(r, box);
        return;
    }
    const SDL_FRect at = whole(*box);
    box = &at;
    // Row by row down to where the sides are straight: what is inside the outer edge and outside the inner.
    const int n = int(std::ceil(std::max(rad, line)));
    const float inner = std::max(0.0f, rad - line);
    std::vector<SDL_FRect> rows;
    auto row = [&](float y, float from_edge) {
        const float a = std::round(inset(s.corner, rad, from_edge));
        if (from_edge < line)
        {
            rows.push_back({box->x + a, y, box->w - 2 * a, 1});
            return;
        }
        const float b = std::max(a + 1, line + std::round(inset(s.corner, inner, from_edge - line)));
        rows.push_back({box->x + a, y, b - a, 1});
        rows.push_back({box->x + box->w - b, y, b - a, 1});
    };
    for (int i = 0; i < n && float(i) < box->h / 2; ++i)
    {
        row(box->y + float(i), float(i));
        if (box->h - 1 - float(i) > float(i)) row(box->y + box->h - 1 - float(i), float(i));
    }
    if (const float h = box->h - 2 * float(n); h > 0)
    {
        rows.push_back({box->x, box->y + float(n), line, h});
        rows.push_back({box->x + box->w - line, box->y + float(n), line, h});
    }
    SDL_RenderFillRects(r, rows.data(), int(rows.size()));
}

SDL_Color ui_ink(const Theme& th) { return g_style.ink.value_or(menu_ink(th)); }
SDL_Color ui_ink(SDL_Color own) { return g_style.ink.value_or(own); }
SDL_Color ui_edge(const Theme& th) { return g_style.ink.value_or(th.edge); }
SDL_Color ui_ground(const Theme& th) { return g_style.ground.value_or(th.bg); }
SDL_Color ui_text() { return g_style.text.value_or(SDL_Color{255, 255, 255, 255}); }
SDL_Color ui_quiet() { return g_style.quiet.value_or(SDL_Color{150, 150, 150, 255}); }

} // namespace hallway
