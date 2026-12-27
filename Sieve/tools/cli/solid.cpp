// Sieve CLI — `sieve solid`: pictures to solids and back (IDEAS §19.311; SPECIFICATIONS §12.0v).
//
//   --shots MODEL    a model photographed from round it: pictures, their depths, and views.ini
//   --views FOLDER   a solid from such a folder, or from photographs taken at known angles
//   --picture FILE   a solid from one picture: the near and far side by the depth models
//   --dream K        the same from the K-th picture a diffusion model makes from noise
//   --show MODEL     a picture of a model from an angle, or from round it
//
// views.ini holds a line for each view: `view = TURN RISE PICTURE [DEPTH]`, the angle in steps of 15
// degrees (sieve/views.hpp), the files beside it. A DEPTH is a picture whose brightness is the nearness,
// 0 nothing; without one, the picture's background is cut away and its outline alone counts.
#include "cli/args.hpp"
#include "cli/depth_run.hpp"
#include "cli/dictionaries.hpp"
#include "cli/diffusion_run.hpp"
#include "cli/image_io.hpp"
#include "cli/picture_solid.hpp"
#include "cli/vault.hpp"
#include "sieve/importers.hpp"
#include "sieve/text.hpp"
#include "sieve/paths.hpp"
#include "sieve/views.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace sieve::cli {

namespace {

using namespace views;

[[noreturn]] void bad(const std::string& why) { throw std::invalid_argument(why); }

std::string read_bytes(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    if (!in) bad("cannot read " + u8(p));
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

void write_bytes(const fs::path& p, const std::string& t)
{
    vault::check_bytes(std::vector<uint8_t>(t.begin(), t.end()), u8(p.filename())); // the vault
    std::ofstream out(p, std::ios::binary);
    if (!out || !out.write(t.data(), std::streamsize(t.size()))) bad("cannot write " + u8(p));
}

RgbaImage read_picture(const fs::path& p)
{
    const std::string bytes = read_bytes(p);
    const std::vector<uint8_t> raw(bytes.begin(), bytes.end());
    vault::check_bytes(raw, u8(p)); // the vault: a withheld file is never read
    return decode_image_frames(raw.data(), raw.size(), u8(p), nullptr, true).at(0);
}

void write_picture(const fs::path& p, uint32_t w, uint32_t h, const std::vector<uint32_t>& rgb, uint32_t scale = 1)
{
    std::vector<Rgb> px;
    for (const uint32_t c : rgb) px.push_back(Rgb{uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)});
    write_png(u8(p), w, h, px, scale);
}

Solid read_model_solid(const fs::path& p)
{
    std::string bytes = read_bytes(p);
    vault::check_bytes(std::vector<uint8_t>(bytes.begin(), bytes.end()), u8(p));
    auto beside = [&](const std::string& name) -> std::optional<std::string> {
        if (!import_uri_is_local(name) || !fs::is_regular_file(p.parent_path() / from_u8(name))) return std::nullopt;
        return read_bytes(p.parent_path() / from_u8(name));
    };
    const size_t first = bytes.find_first_not_of(" \t\r\n");
    if (bytes.rfind("glTF", 0) == 0 || (first != std::string::npos && bytes[first] == '{'))
    {
        const ImportedModel m = read_model(bytes, beside);
        std::string obj;
        for (const auto& v : m.mesh.verts) obj += "v " + nine_digits(v.x) + " " + nine_digits(v.y) + " " + nine_digits(v.z) + "\n";
        for (const auto& f : m.mesh.faces) obj += "f " + std::to_string(f.a + 1) + " " + std::to_string(f.b + 1) + " " + std::to_string(f.c + 1) + "\n";
        bytes = obj;
    }
    std::istringstream in(bytes);
    return solid_of_obj(in, [&](const std::string& n) { return beside(n).value_or(std::string()); });
}

int whole(const std::string& t, const char* what)
{
    size_t used = 0;
    int v = 0;
    try
    {
        v = std::stoi(t, &used);
    }
    catch (const std::exception&)
    {
        used = 0;
    }
    if (!used || used != t.size()) bad(std::string(what) + " must be a whole number: " + t);
    return v;
}

std::vector<int> wholes(const std::string& t, const char* what)
{
    std::vector<int> out;
    std::istringstream in(t);
    for (std::string p; std::getline(in, p, ',');) out.push_back(whole(p, what));
    if (out.empty()) bad(std::string(what) + ": none given");
    return out;
}

std::string two(int n) { return (n < 10 ? "0" : "") + std::to_string(n); }

int shots(const Args& a)
{
    if (!a.has("out")) bad("sieve solid --shots MODEL --out FOLDER");
    const Solid s = read_model_solid(from_u8(a.get("shots")));
    const fs::path dir = from_u8(a.get("out"));
    if (fs::exists(dir / "views.ini")) bad(u8(dir) + " already holds views: give a new folder");
    const uint32_t side = a.get_positive("side", 96), turns = a.get_positive("turns", 8);
    if (24 % turns) bad("--turns: a number that divides 24 (1, 2, 3, 4, 6, 8, 12 or 24)");
    fs::create_directories(dir);
    std::string ini = "; sieve solid: " + std::string(kViewsVersion) + ", each view its turn and rise in steps of 15 degrees, its picture, its depth\n";
    int n = 0;
    for (const int rise : wholes(a.get("rises", "-2,0,2"), "--rises"))
        for (uint32_t k = 0; k < turns; ++k)
        {
            const View v = capture(s, side, {int32_t(k * 24 / turns), rise});
            std::vector<uint32_t> grey;
            for (const int32_t d : v.depth) grey.push_back(uint32_t(depth_to_grey(d)) * 0x010101u);
            const std::string name = two(++n);
            write_picture(dir / (name + ".png"), side, side, v.rgb), write_picture(dir / (name + "-depth.png"), side, side, grey);
            ini += "view = " + std::to_string(v.angle.turn) + " " + std::to_string(rise) + " " + name + ".png " + name + "-depth.png\n";
        }
    write_bytes(dir / "views.ini", ini);
    std::cout << "wrote " << n << " views of " << s.faces.size() << " triangles to " << u8(dir) << "\n";
    return 0;
}

// The .obj, and beside it the .mtl of its colours.
// `open_as`: said in place of the open edges where they are meant.
void write_solid(const fs::path& out, const Solid& s, const std::string& note, const std::string& open_as = "")
{
    fs::path mtl = out;
    mtl.replace_extension(".mtl");
    if (mtl == out) bad("--out: an .obj");
    write_bytes(out, obj_of(s, u8(mtl.filename()), note));
    write_bytes(mtl, mtl_of(s));
    std::cout << "wrote " << u8(out) << ": " << s.points.size() << " corners, " << s.faces.size() << " triangles";
    if (!open_as.empty()) std::cout << ", " << open_as;
    else if (const size_t open = open_edges(s)) std::cout << ", " << open << " open edges";
    else std::cout << ", closed";
    std::cout << "\n";
}

int from_views(const Args& a)
{
    if (!a.has("out")) bad("sieve solid --views FOLDER --out FILE.obj");
    const fs::path dir = from_u8(a.get("views"));
    std::istringstream in(read_bytes(dir / "views.ini"));
    const uint32_t side = a.get_positive("side", 96), grid = a.get_positive("grid", 64), smooth = a.get_u32("smooth", 1);
    std::vector<View> all;
    size_t outlines = 0;
    for (std::string line; std::getline(in, line);)
    {
        std::istringstream l(line);
        std::string key, eq, turn, rise, picture, depth, more;
        l >> key;
        if (key.empty() || key[0] == ';' || key[0] == '#') continue;
        if (key != "view" || !(l >> eq >> turn >> rise >> picture) || eq != "=") bad("views.ini: a line is `view = TURN RISE PICTURE [DEPTH]`: " + line);
        l >> depth;
        if (l >> more) bad("views.ini: too much on a line: " + line);
        for (const std::string& n : {picture, depth})
            if (!n.empty() && !import_uri_is_local(n)) bad("views.ini: a file beside it, not " + n);
        View v;
        v.side = side, v.angle = {whole(turn, "views.ini: a turn"), whole(rise, "views.ini: a rise")};
        const RgbaImage sq = squared(read_picture(dir / from_u8(picture)), side);
        for (size_t i = 0; i < size_t(side) * side; ++i) v.rgb.push_back(uint32_t(sq.rgba[4 * i]) << 16 | uint32_t(sq.rgba[4 * i + 1]) << 8 | sq.rgba[4 * i + 2]);
        if (depth.empty() || a.has("outlines"))
        {
            const std::vector<uint8_t> m = cut_out(sq, true);
            if (m.empty()) bad(picture + ": its background cannot be told from the thing (it needs a plain one, or a depth)");
            for (const uint8_t b : m) v.depth.push_back(b ? kUnknown : kNone);
            ++outlines;
        }
        else
        {
            // (each cell from its middle: depths are never averaged across an edge)
            const RgbaImage d = read_picture(dir / from_u8(depth));
            if (d.width != d.height) bad(depth + ": a depth is as wide as it is high");
            for (uint64_t y = 0; y < side; ++y)
                for (uint64_t x = 0; x < side; ++x)
                    v.depth.push_back(grey_to_depth(d.rgba[size_t((2 * y + 1) * d.height / (2 * side) * d.width + (2 * x + 1) * d.width / (2 * side)) * 4]));
        }
        all.push_back(std::move(v));
    }
    const Solid s = a.has("blocks") ? rebuild_blocks(all, grid) : rebuild(all, grid, smooth);
    if (s.faces.empty()) bad("the views agree on nothing: check their angles");
    std::cout << all.size() << " views, " << outlines << " of them by their outline alone\n";
    write_solid(from_u8(a.get("out")), s, "a solid from " + std::to_string(all.size()) + " views", a.has("blocks") ? "cubes, their faces joined" : "");
    return 0;
}

// A training run by its folder, or by its name in the training folder beside the programs.
fs::path run_folder(const std::string& given, const char* holds)
{
    const fs::path p = from_u8(given);
    if (fs::exists(p / holds)) return p;
    return find_data_folder("training") / p;
}

std::string grid_of(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, uint32_t w, uint32_t bw)
{
    std::string t;
    for (uint32_t y = 0; y < std::max(w, bw); ++y)
    {
        t += "  ";
        for (uint32_t x = 0; x < w; ++x) t += y < w ? (a[size_t(y) * w + x] ? "0123456789abcdef"[a[size_t(y) * w + x]] : '.') : ' ';
        t += "    ";
        for (uint32_t x = 0; x < bw && y < bw; ++x) t += b[size_t(y) * bw + x] ? "0123456789abcdef"[b[size_t(y) * bw + x]] : '.';
        t += "\n";
    }
    return t;
}

RgbaImage dreamt(const Args& a)
{
    const PictureModel m = load_picture_model(run_folder(a.get("painter", "solids-2x32"), "diffusion.ini"));
    if (m.recipe.audio()) bad("--painter: a run that makes pictures, not melodies");
    const int k = whole(a.get("dream"), "--dream");
    if (k < 1) bad("--dream K: from 1");
    const Palette& pal = palette_by_id(m.recipe.palette);
    const std::vector<uint32_t> u = m.picture(uint64_t(k));
    // (each cell eight pixels a side, so the picture is cut and coloured by whole cells)
    RgbaImage img;
    const uint32_t w = m.recipe.setup.width, h = m.recipe.setup.height, by = 8;
    img.width = w * by, img.height = h * by;
    for (uint32_t y = 0; y < img.height; ++y)
        for (uint32_t x = 0; x < img.width; ++x)
        {
            const Rgb c = pal.colour(u[size_t(y / by) * w + x / by]);
            for (const uint8_t b : {c.r, c.g, c.b, uint8_t(255)}) img.rgba.push_back(b);
        }
    return img;
}

int from_picture(const Args& a)
{
    if (!a.has("out")) bad("sieve solid --picture FILE --out FILE.obj");
    SolidPlan plan;
    plan.side = a.get_positive("side", plan.side), plan.grid = a.get_positive("grid", plan.grid), plan.smooth = a.get_u32("smooth", plan.smooth);
    plan.blocks = a.has("blocks"), plan.scene = a.has("scene"), plan.keep_light = a.has("keep-light"), plan.square = a.has("square-edges");
    if (plan.side < 8 || plan.side > kMostSide) bad("--side: 8 to " + std::to_string(kMostSide));
    const RgbaImage pic = a.has("dream") ? dreamt(a) : read_picture(from_u8(a.get("picture")));
    const DepthModel front = load_depth_model(run_folder(a.get("front", "depth-cut-2x32"), "depth.ini"));
    const DepthModel back = load_depth_model(run_folder(a.get("back", "depth-back-2x32"), "depth.ini"));
    const PictureSolid p = solid_of_picture(pic, front, back, plan);
    std::cout << "near side  far side (f nearest the picture's eye, 1 farthest)\n"
              << grid_of(p.depth_near, p.depth_far, front.recipe.setup.width, back.recipe.setup.width);
    if (p.light.strength)
        std::cout << "light: from turn " << p.light.from.turn << ", rise " << p.light.from.rise << " (steps of 15 degrees), "
                  << p.light.strength * 100 / 256 << "% of the brightness" << (plan.keep_light ? "" : ", taken off") << "\n";
    else std::cout << "light: none found\n";
    if (a.has("relight"))
    {
        const std::vector<int> l = wholes(a.get("relight"), "--relight");
        if (l.size() != 2 || !a.has("png")) bad("--relight TURN,RISE needs --png FILE for the picture lit so");
        // (its own light is off it already, unless it was kept)
        const std::vector<uint32_t> lit = relight(p.near_side, plan.keep_light && p.light.strength ? p.light : Light{}, Light{{l[0], l[1]}, 72, 184});
        std::vector<uint32_t> on_black = lit;
        for (size_t i = 0; i < on_black.size(); ++i)
            if (p.near_side.depth[i] == kNone) on_black[i] = 0;
        write_picture(from_u8(a.get("png")), plan.side, plan.side, on_black, a.get_positive("scale", 2));
        std::cout << "wrote " << a.get("png") << " (lit from turn " << l[0] << ", rise " << l[1] << ")\n";
    }
    write_solid(from_u8(a.get("out")), p.solid, plan.scene ? "a scene from one picture" : "a solid from one picture, its far side guessed",
                plan.scene ? "with its floor and its wall" : plan.blocks ? "cubes, their faces joined" : "");
    return 0;
}

int show(const Args& a)
{
    if (!a.has("png")) bad("sieve solid --show MODEL --png FILE");
    const Solid s = read_model_solid(from_u8(a.get("show")));
    const uint32_t side = a.get_positive("side", 128), sheet = a.get_positive("sheet", 1);
    if (24 % sheet) bad("--sheet: a number that divides 24");
    if (side > kMostSide) bad("--side: at most " + std::to_string(kMostSide));
    const int turn = whole(a.get("turn", "0"), "--turn"), rise = whole(a.get("rise", "1"), "--rise");
    std::vector<uint32_t> px(size_t(side) * side * sheet);
    for (uint32_t k = 0; k < sheet; ++k)
    {
        const RgbaImage i = shown(s, side, {int32_t(((turn + int(k * 24 / sheet)) % 24 + 24) % 24), rise}, 0x1C1C20);
        for (uint32_t y = 0; y < side; ++y)
            for (uint32_t x = 0; x < side; ++x)
            {
                const uint8_t* q = &i.rgba[(size_t(y) * side + x) * 4];
                px[size_t(y) * side * sheet + size_t(k) * side + x] = uint32_t(q[0]) << 16 | uint32_t(q[1]) << 8 | q[2];
            }
    }
    write_picture(from_u8(a.get("png")), side * sheet, side, px, a.get_positive("scale", 1));
    std::cout << "wrote " << a.get("png") << "\n";
    return 0;
}

} // namespace

int cmd_solid(const Args& a)
{
    int asked = 0;
    for (const char* k : {"shots", "views", "picture", "dream", "show"}) asked += a.has(k);
    if (asked != 1) bad("sieve solid needs one of --shots MODEL, --views FOLDER, --picture FILE, --dream K or --show MODEL");
    if (a.has("shots")) return shots(a);
    if (a.has("views")) return from_views(a);
    if (a.has("show")) return show(a);
    return from_picture(a);
}

} // namespace sieve::cli
