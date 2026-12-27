// Sieve CLI — from a picture to a solid and a scene (tools/cli/picture_solid.hpp).
#include "cli/picture_solid.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>

namespace sieve::cli {

using namespace views;

namespace {

uint32_t rgb_at(const RgbaImage& i, size_t k) { return uint32_t(i.rgba[4 * k]) << 16 | uint32_t(i.rgba[4 * k + 1]) << 8 | i.rgba[4 * k + 2]; }
int part_of(uint32_t c, int k) { return int(c >> (16 - 8 * k) & 255); }
int apart(uint32_t a, uint32_t b) { return std::abs(part_of(a, 0) - part_of(b, 0)) + std::abs(part_of(a, 1) - part_of(b, 1)) + std::abs(part_of(a, 2) - part_of(b, 2)); }

// The largest piece of a mask alone, its holes kept.
void largest_only(std::vector<uint8_t>& m, uint32_t side)
{
    std::vector<uint32_t> piece(m.size(), 0);
    std::vector<size_t> size{0};
    for (size_t i = 0; i < m.size(); ++i)
    {
        if (!m[i] || piece[i]) continue;
        size.push_back(0);
        const uint32_t id = uint32_t(size.size() - 1);
        std::vector<size_t> todo{i};
        piece[i] = id;
        while (!todo.empty())
        {
            const size_t k = todo.back();
            todo.pop_back();
            ++size[id];
            const size_t x = k % side, y = k / side;
            auto go = [&](size_t q) {
                if (m[q] && !piece[q]) piece[q] = id, todo.push_back(q);
            };
            if (x) go(k - 1);
            if (x + 1 < side) go(k + 1);
            if (y) go(k - side);
            if (y + 1 < side) go(k + side);
        }
    }
    const uint32_t best = uint32_t(std::max_element(size.begin(), size.end()) - size.begin());
    for (size_t i = 0; i < m.size(); ++i) m[i] = m[i] && piece[i] == best;
}

// The background with the thing taken out of it: across each row between what is either side (so a
// horizon runs on behind it), or down each column where a row has nothing.
std::vector<uint32_t> behind(const std::vector<uint32_t>& rgb, const std::vector<uint8_t>& mask, uint32_t side)
{
    std::vector<uint32_t> out = rgb;
    auto run = [&](size_t start, size_t step, std::vector<uint8_t>& left) {
        int64_t last = -1;
        for (uint32_t i = 0; i <= side; ++i)
        {
            if (i < side && left[start + i * step]) continue;
            if (last + 1 < int64_t(i) && (last >= 0 || i < side))
            {
                const uint32_t a = last >= 0 ? out[start + size_t(last) * step] : out[start + i * step], b = i < side ? out[start + i * step] : a;
                for (int64_t k = last + 1; k < int64_t(i); ++k)
                {
                    uint32_t c = 0;
                    for (int j = 0; j < 3; ++j)
                        c = c << 8 | uint32_t((part_of(a, j) * (int64_t(i) - k) + part_of(b, j) * (k - last)) / (int64_t(i) - last));
                    out[start + size_t(k) * step] = c;
                    left[start + size_t(k) * step] = 0;
                }
            }
            last = i;
        }
    };
    // (grown by a cell: the thing's edge has its own colour mixed into the background's)
    std::vector<uint8_t> left = mask;
    for (size_t i = 0; i < mask.size(); ++i)
        if (mask[i])
        {
            const size_t x = i % side, y = i / side;
            if (x) left[i - 1] = 1;
            if (x + 1 < side) left[i + 1] = 1;
            if (y) left[i - side] = 1;
            if (y + 1 < side) left[i + side] = 1;
        }
    std::vector<uint8_t> all = left;
    for (uint32_t y = 0; y < side; ++y)
    {
        bool any = false;
        for (uint32_t x = 0; x < side; ++x) any = any || !left[size_t(y) * side + x];
        if (any) run(size_t(y) * side, 1, all);
    }
    for (uint32_t x = 0; x < side; ++x) run(x, side, all);
    return out;
}

} // namespace

RgbaImage squared(const RgbaImage& img, uint32_t side)
{
    if (!img.width || !img.height || img.rgba.size() != size_t(img.width) * img.height * 4) throw std::invalid_argument("an empty picture");
    const uint64_t big = std::max(img.width, img.height), ox = (big - img.width) / 2, oy = (big - img.height) / 2;
    RgbaImage out;
    out.width = out.height = side;
    out.rgba.assign(size_t(side) * side * 4, 0);
    for (uint64_t y = 0; y < side; ++y)
        for (uint64_t x = 0; x < side; ++x)
        {
            const uint64_t x0 = x * big / side, x1 = std::max(x0 + 1, (x + 1) * big / side), y0 = y * big / side, y1 = std::max(y0 + 1, (y + 1) * big / side);
            uint64_t sum[3] = {0, 0, 0}, clear = 0, cells = 0;
            for (uint64_t sy = y0; sy < y1; ++sy)
                for (uint64_t sx = x0; sx < x1; ++sx)
                {
                    ++cells;
                    if (sx < ox || sy < oy || sx - ox >= img.width || sy - oy >= img.height) continue;
                    const uint8_t* p = &img.rgba[((sy - oy) * img.width + (sx - ox)) * 4];
                    for (int k = 0; k < 3; ++k) sum[k] += uint64_t(p[k]) * p[3];
                    clear += p[3];
                }
            uint8_t* q = &out.rgba[(y * side + x) * 4];
            for (int k = 0; k < 3; ++k) q[k] = clear ? uint8_t(sum[k] / clear) : 0;
            q[3] = uint8_t(clear / cells);
        }
    return out;
}

std::vector<uint8_t> cut_out(const RgbaImage& sq, bool holes)
{
    const uint32_t side = sq.width;
    const size_t n = size_t(side) * side;
    std::vector<uint8_t> thing(n, 1);
    // Each reached cell keeps the colour of the edge cell it was reached from.
    std::vector<std::pair<size_t, uint32_t>> todo;
    auto clear = [&](size_t i) { return sq.rgba[4 * i + 3] < 128; };
    for (size_t i = 0; i < n; ++i)
    {
        const size_t x = i % side, y = i / side;
        const bool edge = !x || !y || x + 1 == side || y + 1 == side;
        // (what is clear, and what lies beside it: a picture's own edge, where it did not fill the square)
        const bool beside = !clear(i) && ((x && clear(i - 1)) || (x + 1 < side && clear(i + 1)) || (y && clear(i - side)) || (y + 1 < side && clear(i + side)));
        if (clear(i)) thing[i] = 0;
        else if (edge || beside) thing[i] = 0, todo.push_back({i, rgb_at(sq, i)});
    }
    // Where most of the edge is about one colour, an edge cell of another is a thing that runs off the
    // picture, not background.
    if (!todo.empty())
    {
        size_t most = 0;
        uint32_t commonest = 0;
        for (size_t k = 0; k < todo.size(); k += 1 + todo.size() / 256)
        {
            size_t like = 0;
            for (const auto& t : todo) like += apart(t.second, todo[k].second) <= 36;
            if (like > most) most = like, commonest = todo[k].second;
        }
        if (2 * most >= todo.size())
            std::erase_if(todo, [&](const auto& t) {
                const bool other = apart(t.second, commonest) > 48;
                if (other) thing[t.first] = 1;
                return other;
            });
    }
    const size_t seeds = todo.size();
    // A picture with a clear background is cut by that alone.
    size_t clear_cells = 0, whole_rows = 0, whole_columns = 0;
    for (size_t i = 0; i < n; ++i) clear_cells += clear(i);
    for (uint32_t k = 0; k < side; ++k)
    {
        bool row = true, column = true;
        for (uint32_t j = 0; j < side; ++j) row = row && clear(size_t(k) * side + j), column = column && clear(size_t(j) * side + k);
        whole_rows += row, whole_columns += column;
    }
    if (clear_cells > whole_rows * side + whole_columns * side - whole_rows * whole_columns + n / 50)
        for (size_t i = 0; i < n; ++i) thing[i] = !clear(i);
    else
        for (size_t at = 0; at < todo.size(); ++at)
        {
            const auto [i, from] = todo[at];
            const size_t x = i % side, y = i / side;
            auto go = [&](size_t q) {
                if (!thing[q]) return;
                const uint32_t c = rgb_at(sq, q);
                if (apart(c, rgb_at(sq, i)) > 24 || apart(c, from) > 48) return;
                thing[q] = 0, todo.push_back({q, from});
            };
            if (x) go(i - 1);
            if (x + 1 < side) go(i + 1);
            if (y) go(i - side);
            if (y + 1 < side) go(i + side);
        }
    if (holes && seeds)
    {
        int64_t sum[3] = {0, 0, 0};
        for (size_t k = 0; k < seeds; ++k)
            for (int j = 0; j < 3; ++j) sum[j] += part_of(todo[k].second, j);
        const uint32_t mean = uint32_t(sum[0] / int64_t(seeds)) << 16 | uint32_t(sum[1] / int64_t(seeds)) << 8 | uint32_t(sum[2] / int64_t(seeds));
        bool plain = true;
        for (size_t k = 0; k < seeds; ++k) plain = plain && apart(todo[k].second, mean) <= 24;
        for (size_t i = 0; plain && i < n; ++i) thing[i] = thing[i] && apart(rgb_at(sq, i), mean) > 24;
    }
    largest_only(thing, side);
    const size_t cells = size_t(std::count(thing.begin(), thing.end(), 1));
    if (cells * 50 < n || cells * 100 > n * 85) return {};
    return thing;
}

PictureSolid solid_of_picture(const RgbaImage& picture, const DepthModel& near_model, const DepthModel& far_model, const SolidPlan& plan)
{
    for (const DepthModel* m : {&near_model, &far_model})
        if (m->recipe.palette != "grey16" || m->recipe.setup.width != m->recipe.setup.height) throw std::invalid_argument("a solid needs depth runs of square grey16 pictures");
    PictureSolid out;
    const uint32_t N = plan.side;
    const RgbaImage whole = squared(picture, N);
    std::vector<uint8_t> mask = cut_out(whole);
    if (mask.empty())
        throw std::invalid_argument("the thing cannot be told from what is behind it: give a picture of one thing before a plain background, or one with a clear background");
    // The square round the thing, a little room about it, as the models' own pictures are framed.
    int64_t x0 = 0, y0 = 0, size = N;
    {
        int64_t lx = N, ly = N, hx = 0, hy = 0;
        for (size_t i = 0; i < mask.size(); ++i)
            if (mask[i]) lx = std::min<int64_t>(lx, i % N), hx = std::max<int64_t>(hx, i % N), ly = std::min<int64_t>(ly, i / N), hy = std::max<int64_t>(hy, i / N);
        size = std::max(hx - lx, hy - ly) + 1;
        size += std::max<int64_t>(2, size / 5);
        x0 = (lx + hx + 1 - size) / 2, y0 = (ly + hy + 1 - size) / 2;
    }
    // That square again from the picture itself, as fine as `side`.
    const int64_t big = std::max(picture.width, picture.height), ox = (big - picture.width) / 2, oy = (big - picture.height) / 2;
    const int64_t cx = x0 * big / N - ox, cy = y0 * big / N - oy, cs = std::max<int64_t>(1, size * big / N);
    RgbaImage crop;
    crop.width = crop.height = uint32_t(cs);
    crop.rgba.assign(size_t(cs * cs * 4), 0);
    for (int64_t y = 0; y < cs; ++y)
        for (int64_t x = 0; x < cs; ++x)
        {
            const int64_t sx = std::clamp<int64_t>(cx + x, 0, picture.width - 1), sy = std::clamp<int64_t>(cy + y, 0, picture.height - 1);
            std::copy_n(&picture.rgba[size_t(sy * picture.width + sx) * 4], 4, &crop.rgba[size_t(y * cs + x) * 4]);
        }
    const RgbaImage fine = squared(crop, N);
    std::vector<uint32_t> rgb(size_t(N) * N);
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = rgb_at(fine, i);
    std::vector<uint8_t> fine_mask;
    for (int64_t y = 0; y < N; ++y)
        for (int64_t x = 0; x < N; ++x)
        {
            const int64_t mx = x0 + (2 * x + 1) * size / (2 * N), my = y0 + (2 * y + 1) * size / (2 * N);
            fine_mask.push_back(mx >= 0 && my >= 0 && mx < N && my < N && mask[size_t(my * N + mx)]);
        }
    // What the models read: the thing alone on black, in greys whose brightest twentieth is their 14, as
    // the pictures they were trained on are; a cell is the thing's where at least half of it is.
    std::vector<uint32_t> greys;
    for (size_t i = 0; i < rgb.size(); ++i)
        if (fine_mask[i]) greys.push_back((299u * uint32_t(part_of(rgb[i], 0)) + 587u * uint32_t(part_of(rgb[i], 1)) + 114u * uint32_t(part_of(rgb[i], 2))) / 1000);
    std::sort(greys.begin(), greys.end());
    const uint32_t bright = greys.empty() ? 1 : std::max(1u, greys[(greys.size() - 1) * 19 / 20]);
    auto ask = [&](const DepthModel& m) {
        const uint32_t cells = m.recipe.setup.width;
        std::vector<uint32_t> read(size_t(cells) * cells, 0);
        for (uint32_t cy2 = 0; cy2 < cells; ++cy2)
            for (uint32_t cx2 = 0; cx2 < cells; ++cx2)
            {
                uint32_t in = 0, all = 0, sum = 0;
                for (uint32_t y = cy2 * N / cells; y < (cy2 + 1) * N / cells; ++y)
                    for (uint32_t x = cx2 * N / cells; x < (cx2 + 1) * N / cells; ++x)
                    {
                        const size_t i = size_t(y) * N + x;
                        ++all;
                        if (!fine_mask[i]) continue;
                        ++in, sum += (299u * uint32_t(part_of(rgb[i], 0)) + 587u * uint32_t(part_of(rgb[i], 1)) + 114u * uint32_t(part_of(rgb[i], 2))) / 1000;
                    }
                if (in && 2 * in >= all) read[size_t(cy2) * cells + cx2] = std::clamp((sum * 28 / (in * bright) + 1) / 2, 1u, 15u);
            }
        return m.depth_of(read);
    };
    out.depth_near = ask(near_model), out.depth_far = ask(far_model);
    const uint32_t w = near_model.recipe.setup.width, fw = far_model.recipe.setup.width;
    out.near_side = view_of_depth(out.depth_near, w, w, N, rgb, fine_mask);
    out.light = find_light(out.near_side);
    if (!plan.keep_light && out.light.strength) out.near_side.rgb = relight(out.near_side, out.light, Light{});
    out.far_side = view_of_depth(out.depth_far, fw, fw, N, out.near_side.rgb, fine_mask, true);
    // The outline's own cells hold some of the background's colour: they take the nearest further in.
    for (View* v : {&out.near_side, &out.far_side})
    {
        const std::vector<uint32_t> was = v->rgb;
        auto deep = [&](int64_t x, int64_t y) {
            for (int64_t j = y - 1; j <= y + 1; ++j)
                for (int64_t i = x - 1; i <= x + 1; ++i)
                    if (i < 0 || j < 0 || i >= N || j >= N || v->depth[size_t(j * N + i)] == kNone) return false;
            return true;
        };
        for (int64_t y = 0; y < N; ++y)
            for (int64_t x = 0; x < N; ++x)
            {
                if (v->depth[size_t(y * N + x)] == kNone || deep(x, y)) continue;
                int64_t best = 1 << 20;
                for (int64_t j = std::max<int64_t>(0, y - 3); j <= std::min<int64_t>(N - 1, y + 3); ++j)
                    for (int64_t i = std::max<int64_t>(0, x - 3); i <= std::min<int64_t>(N - 1, x + 3); ++i)
                        if (const int64_t d = (i - x) * (i - x) + (j - y) * (j - y); d < best && deep(i, j)) best = d, v->rgb[size_t(y * N + x)] = was[size_t(j * N + i)];
            }
    }
    if (plan.square) part(out.near_side, out.far_side);
    else round_off(out.near_side, out.far_side);
    const std::vector<View> both{out.near_side, out.far_side};
    out.solid = plan.blocks ? rebuild_blocks(both, plan.grid) : rebuild(both, plan.grid, plan.smooth);
    if (out.solid.faces.empty()) throw std::invalid_argument("the thing is too small for a grid of " + std::to_string(plan.grid));
    if (!plan.scene) return out;

    // The scene: the thing at its own size and place, standing on a floor that comes forward from the
    // foot of a wall behind it, both painted with what the picture has there once the thing is out.
    Solid& s = out.solid;
    int64_t foot = kOne;
    for (Point& p : s.points)
    {
        p[0] = int32_t((int64_t(p[0]) * size + (2 * x0 + size - N) * kOne) / N);
        p[1] = int32_t((int64_t(p[1]) * size - (2 * y0 + size - N) * kOne) / N);
        p[2] = int32_t(int64_t(p[2]) * size / N);
        foot = std::min<int64_t>(foot, p[1]);
    }
    std::vector<uint32_t> back(size_t(N) * N);
    std::vector<uint8_t> place = mask;
    for (size_t i = 0; i < back.size(); ++i) back[i] = rgb_at(whole, i);
    for (size_t i = 0; i < back.size(); ++i)
        if (whole.rgba[4 * i + 3] < 128) place[i] = 1; // (beyond the picture's own edge)
    back = behind(back, place, N);
    // Where the floor begins: the row, above the thing's foot, across which the background changes most;
    // where none stands out, an eighth of the picture above the foot.
    const int64_t foot_row = std::clamp<int64_t>((kOne - foot) * N / (2 * kOne), 1, N - 1);
    int64_t join = std::max<int64_t>(1, foot_row - N / 8), most = 24;
    for (int64_t y = N / 5; y <= foot_row; ++y)
    {
        int64_t change = 0;
        for (int64_t x = 0; x < N; ++x) change += apart(back[size_t(y * N + x)], back[size_t((y - 1) * N + x)]);
        if (change / N > most) most = change / N, join = y;
    }
    const int64_t cells = 48;
    auto sheet = [&](int64_t row0, int64_t row1, const std::function<Point(int64_t, int64_t)>& at) { // at(column, row) of the sheet's grid
        if (row1 <= row0) return;
        const uint32_t base = uint32_t(s.points.size());
        for (int64_t j = 0; j <= cells; ++j)
            for (int64_t i = 0; i <= cells; ++i) s.points.push_back(at(i, j));
        for (int64_t j = 0; j < cells; ++j)
            for (int64_t i = 0; i < cells; ++i)
            {
                const int64_t px = (2 * i + 1) * N / (2 * cells), py = row0 + (2 * j + 1) * (row1 - row0) / (2 * cells);
                const uint32_t c = back[size_t(std::min<int64_t>(py, N - 1) * N + px)], a = base + uint32_t(j * (cells + 1) + i), b = a + 1, d = a + uint32_t(cells) + 1, e = d + 1;
                s.faces.push_back({a, d, b, c}), s.faces.push_back({b, d, e, c});
            }
    };
    auto across = [&](int64_t i) { return int32_t((2 * i - cells) * kOne / cells); };
    sheet(0, join, [&](int64_t i, int64_t j) { return Point{across(i), int32_t(kOne - j * (kOne - foot) / cells), -kOne}; });
    sheet(join, N, [&](int64_t i, int64_t j) { return Point{across(i), int32_t(foot), across(j)}; });
    return out;
}

Solid solid_of_obj(std::istream& in, const std::function<std::string(const std::string&)>& mtl_text)
{
    std::vector<std::array<double, 3>> v;
    Solid s;
    std::map<std::string, uint32_t> colours;
    uint32_t now = 0x999999;
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream ss(line);
        std::string key;
        ss >> key;
        if (key == "v")
        {
            std::array<double, 3> p{};
            ss >> p[0] >> p[1] >> p[2];
            for (const double c : p)
                if (!std::isfinite(c)) throw std::invalid_argument("a corner that is no number");
            v.push_back(p);
        }
        else if (key == "mtllib")
        {
            std::string name, l, m;
            std::getline(ss >> std::ws, name);
            while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
            std::istringstream mtl(mtl_text(name));
            while (std::getline(mtl, l))
            {
                std::istringstream ls(l);
                std::string k;
                ls >> k;
                if (k == "newmtl") ls >> m;
                double r = 0.6, g = 0.6, b = 0.6;
                if (k == "Kd" && ls >> r >> g >> b)
                {
                    auto u = [](double x) { return uint32_t(std::clamp(x, 0.0, 1.0) * 255 + 0.5); };
                    colours[m] = u(r) << 16 | u(g) << 8 | u(b);
                }
            }
        }
        else if (key == "usemtl")
        {
            std::string name;
            ss >> name;
            const auto it = colours.find(name);
            now = it == colours.end() ? 0x999999 : it->second;
        }
        else if (key == "f")
        {
            std::vector<uint32_t> c;
            for (std::string t; ss >> t;)
            {
                const long long i = std::strtoll(t.c_str(), nullptr, 10), k = i > 0 ? i - 1 : (long long)(v.size()) + i;
                if (!i || k < 0 || k >= (long long)(v.size())) throw std::invalid_argument("a face of a corner that is not there");
                c.push_back(uint32_t(k));
            }
            for (size_t k = 1; k + 1 < c.size(); ++k) s.faces.push_back({c[0], c[k], c[k + 1], now});
            if (s.faces.size() > 2000000) throw std::invalid_argument("more than 2,000,000 triangles");
        }
    }
    if (s.faces.empty()) throw std::invalid_argument("a model with no faces");
    std::array<double, 3> lo = v[0], hi = v[0];
    for (const auto& p : v)
        for (size_t k = 0; k < 3; ++k) lo[k] = std::min(lo[k], p[k]), hi[k] = std::max(hi[k], p[k]);
    // (its farthest corner from its middle just inside the cube, so no view of it is cut off at an edge)
    double most = 1e-12;
    for (const auto& p : v)
    {
        double r = 0;
        for (size_t k = 0; k < 3; ++k) r += (p[k] - (lo[k] + hi[k]) / 2) * (p[k] - (lo[k] + hi[k]) / 2);
        most = std::max(most, std::sqrt(r) * 2 / 0.98);
    }
    for (const auto& p : v)
    {
        Point q;
        for (size_t k = 0; k < 3; ++k) q[k] = int32_t(std::llround((p[k] - (lo[k] + hi[k]) / 2) / most * 2 * kOne));
        s.points.push_back(q);
    }
    return s;
}

RgbaImage shown(const Solid& s, uint32_t side, Angle angle, uint32_t ground)
{
    const uint32_t n = 2 * side <= kMostSide ? 2 : 1, big = n * side;
    const View v = capture(s, big, angle);
    const Frame f = frame_of(angle);
    std::vector<uint32_t> lit(s.faces.size());
    for (size_t k = 0; k < lit.size(); ++k)
    {
        const Point &a = s.points[s.faces[k].a], &b = s.points[s.faces[k].b], &c = s.points[s.faces[k].c];
        const double u[3] = {double(b[0]) - a[0], double(b[1]) - a[1], double(b[2]) - a[2]}, w[3] = {double(c[0]) - a[0], double(c[1]) - a[1], double(c[2]) - a[2]};
        const double m[3] = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        const double len = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        const double facing = len > 0 ? std::fabs(m[0] * double(f.eye[0]) + m[1] * double(f.eye[1]) + m[2] * double(f.eye[2])) / (len * kOne) : 1;
        const double light = 0.35 + 0.65 * std::min(1.0, facing);
        for (int j = 0; j < 3; ++j) lit[k] = lit[k] << 8 | uint32_t(part_of(s.faces[k].rgb, j) * light + 0.5);
    }
    RgbaImage out;
    out.width = out.height = side;
    for (uint32_t y = 0; y < side; ++y)
        for (uint32_t x = 0; x < side; ++x)
        {
            uint32_t sum[3] = {0, 0, 0};
            for (uint32_t j = 0; j < n; ++j)
                for (uint32_t i = 0; i < n; ++i)
                {
                    const uint32_t k = v.face[size_t(y * n + j) * big + x * n + i], c = k ? lit[k - 1] : ground;
                    for (int q = 0; q < 3; ++q) sum[q] += uint32_t(part_of(c, q));
                }
            for (int q = 0; q < 3; ++q) out.rgba.push_back(uint8_t(sum[q] / (n * n)));
            out.rgba.push_back(255);
        }
    return out;
}

uint8_t depth_to_grey(int32_t d)
{
    if (d == kNone) return 0;
    if (d == kUnknown) d = 0;
    return uint8_t(1 + std::clamp<int64_t>((int64_t(d) + kOne) * 255 / (2 * kOne), 0, 254));
}
int32_t grey_to_depth(uint8_t g) { return g ? int32_t((2 * int64_t(g) - 1) * kOne / 255 - kOne) : kNone; }

} // namespace sieve::cli
