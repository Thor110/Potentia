// Sieve — views-v1 (sieve/views.hpp): a model to pictures with depths, and back, in whole numbers.
#include "sieve/views.hpp"

#include "sieve/character_voxels.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <stdexcept>

namespace sieve::views {

namespace {

[[noreturn]] void bad(const std::string& why) { throw std::invalid_argument("views-v1: " + why); }

// Cosines of 0, 15, ... 90 degrees times kOne, rounded.
constexpr int64_t kCos[7] = {16384, 15826, 14189, 11585, 8192, 4240, 0};

int64_t cosine(int32_t step)
{
    step = ((step % 24) + 24) % 24;
    if (step > 12) step = 24 - step;
    return step <= 6 ? kCos[step] : -kCos[12 - step];
}
int64_t sine(int32_t step) { return cosine(step - 6); }

int64_t floor_div(int64_t a, int64_t b) // b > 0
{
    const int64_t q = a / b;
    return a % b < 0 ? q - 1 : q;
}

int64_t along(const std::array<int64_t, 3>& d, const Point& p) { return (d[0] * p[0] + d[1] * p[1] + d[2] * p[2]) >> 14; }

int64_t isqrt(int64_t n)
{
    if (n <= 0) return 0;
    int64_t r = 0;
    for (int64_t bit = int64_t(1) << 31; bit; bit >>= 1)
        if ((r + bit) <= 3037000499 && (r + bit) * (r + bit) <= n) r += bit;
    return r;
}

// num / den (den > 0) with six places, rounded half away from zero.
std::string fixed6(int64_t num, int64_t den)
{
    const uint64_t a = uint64_t(num < 0 ? -num : num), v = (a * 2000000 + uint64_t(den)) / (2 * uint64_t(den));
    std::string frac = std::to_string(v % 1000000);
    return (num < 0 && v ? "-" : "") + std::to_string(v / 1000000) + "." + std::string(6 - frac.size(), '0') + frac;
}

uint32_t to_5bits(uint32_t rgb)
{
    auto k = [](uint32_t v) { return (v >> 3) << 3 | v >> 5; };
    return k(rgb >> 16 & 255) << 16 | k(rgb >> 8 & 255) << 8 | k(rgb & 255);
}

void check_views(std::span<const View> views, uint32_t grid)
{
    if (views.empty()) bad("at least one view");
    if (grid < 4 || grid > kMostGrid) bad("a grid of 4 to " + std::to_string(kMostGrid) + " cells");
    for (const View& v : views) v.check();
}

// The field: grid + 2 samples each way (one row of outside all round), below 0 inside; in the cube's
// units, never more than a cell either way.
struct Field
{
    uint32_t grid = 0, n = 0;
    std::vector<int32_t> f;
    size_t at(uint32_t x, uint32_t y, uint32_t z) const { return (size_t(z) * n + y) * n + x; }
    int32_t middle(int64_t i) const { return int32_t(floor_div((2 * i - 1 - int64_t(grid)) * kOne, grid)); } // of sample i
    int32_t cell() const { return 2 * kOne / int32_t(grid); }
};

// The view's cell over a point; -1 outside the view.
int64_t cell_over(const View& v, const Frame& fr, const Point& p)
{
    const int64_t side = v.side, x = floor_div((along(fr.right, p) + kOne) * side, 2 * kOne), y = floor_div((kOne - along(fr.up, p)) * side, 2 * kOne);
    return x < 0 || y < 0 || x >= side || y >= side ? -1 : y * side + x;
}

Field field_of(std::span<const View> views, uint32_t grid, uint32_t smooth)
{
    Field F;
    F.grid = grid, F.n = grid + 2;
    const int64_t cell = F.cell(), reach = 3 * cell;
    F.f.assign(size_t(F.n) * F.n * F.n, int32_t(cell));
    std::vector<Frame> frames;
    // The nearest and farthest depth at each cell and the four beside it. A view that grazes a surface,
    // or a cell on an edge, holds many depths in one: what is in front of the nearest of them alone is
    // surely outside, and where they lie further apart than the reach no distance is taken from them.
    std::vector<std::vector<std::pair<int32_t, int32_t>>> about;
    for (const View& v : views)
    {
        frames.push_back(frame_of(v.angle));
        auto& a = about.emplace_back(v.depth.size());
        const size_t s = v.side;
        for (size_t i = 0; i < a.size(); ++i)
        {
            const int32_t d = v.depth[i];
            a[i] = {d, d};
            if (d == kNone || d == kUnknown) continue;
            auto take = [&](bool there, size_t q) {
                if (!there || v.depth[q] == kNone || v.depth[q] == kUnknown) return;
                a[i].first = std::max(a[i].first, v.depth[q]), a[i].second = std::min(a[i].second, v.depth[q]);
            };
            take(i % s, i - 1), take(i % s + 1 < s, i + 1), take(i >= s, i - s), take(i + s < a.size(), i + s);
        }
    }
    for (uint32_t z = 1; z <= grid; ++z)
        for (uint32_t y = 1; y <= grid; ++y)
            for (uint32_t x = 1; x <= grid; ++x)
            {
                const Point p{F.middle(x), F.middle(y), F.middle(z)};
                bool out = false;
                int64_t sum = 0, count = 0;
                for (size_t k = 0; k < views.size(); ++k)
                {
                    const int64_t i = cell_over(views[k], frames[k], p);
                    const int32_t d = i < 0 ? kNone : views[k].depth[size_t(i)];
                    if (d == kUnknown) continue;
                    if (d == kNone)
                    {
                        out = true;
                        continue;
                    }
                    const int64_t towards = along(frames[k].eye, p), front = towards - d;
                    const auto [nearest, farthest] = about[k][size_t(i)];
                    if (towards - nearest > reach) out = true;
                    else if (front >= -reach && front <= reach && nearest - farthest <= reach) sum += front, ++count;
                }
                const int64_t mean = count ? floor_div(sum, count) : -cell;
                F.f[F.at(x, y, z)] = int32_t(std::clamp(out ? std::max(mean, cell) : mean, -cell, cell));
            }
    for (uint32_t r = 0; r < smooth; ++r)
    {
        const std::vector<int32_t> was = F.f;
        for (uint32_t z = 1; z <= grid; ++z)
            for (uint32_t y = 1; y <= grid; ++y)
                for (uint32_t x = 1; x <= grid; ++x)
                {
                    const size_t i = F.at(x, y, z), n = F.n;
                    F.f[i] = int32_t(floor_div(2 * int64_t(was[i]) + was[i - 1] + was[i + 1] + was[i - n] + was[i + n] + was[i - n * n] + was[i + n * n], 8));
                }
    }
    return F;
}

// The colour of a surface point facing `normal`: of the views that see something over it, the one it
// faces most among those whose surface is there; where none is, among them all.
uint32_t colour_at(std::span<const View> views, const std::vector<Frame>& frames, const Point& p, const std::array<int64_t, 3>& normal, int64_t reach)
{
    uint32_t best = 0xC0C0C0, spare = 0xC0C0C0;
    int64_t best_facing = INT64_MIN, spare_facing = INT64_MIN;
    for (size_t k = 0; k < views.size(); ++k)
    {
        const int64_t i = cell_over(views[k], frames[k], p);
        if (i < 0 || views[k].depth[size_t(i)] == kNone) continue;
        const int32_t d = views[k].depth[size_t(i)];
        const auto& e = frames[k].eye;
        const int64_t facing = e[0] * normal[0] + e[1] * normal[1] + e[2] * normal[2];
        if (facing > spare_facing) spare_facing = facing, spare = views[k].rgb[size_t(i)];
        const int64_t off = d == kUnknown ? 0 : along(e, p) - d;
        if (off >= -reach && off <= reach && facing > best_facing) best_facing = facing, best = views[k].rgb[size_t(i)];
    }
    return best_facing == INT64_MIN ? spare : best;
}

std::array<int64_t, 3> normal_of(const Point& a, const Point& b, const Point& c)
{
    const int64_t u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    return {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
}

// How steep the depth is at a cell, as a normal in the view's own frame (right, up, eye), and whether
// there is one. A step of more than a quarter of the cube is an edge between things, not a slope.
bool slope_at(const View& v, uint32_t x, uint32_t y, std::array<int64_t, 3>& n)
{
    const uint32_t s = v.side;
    const int32_t d = v.depth[size_t(y) * s + x];
    if (d == kNone || d == kUnknown) return false;
    auto step = [&](int64_t ax, int64_t ay, int64_t bx, int64_t by, int64_t& out) {
        int32_t lo = d, hi = d;
        int64_t cells = 0;
        auto take = [&](int64_t qx, int64_t qy, int32_t& into) {
            if (qx < 0 || qy < 0 || qx >= s || qy >= s) return;
            const int32_t e = v.depth[size_t(qy) * s + size_t(qx)];
            if (e == kNone || e == kUnknown || std::abs(int64_t(e) - d) > kOne / 2) return;
            into = e, ++cells;
        };
        take(ax, ay, lo), take(bx, by, hi);
        if (!cells) return false;
        out = (int64_t(hi) - lo) * s / (2 * cells); // the rise over the cube's half width
        return true;
    };
    int64_t gx = 0, gy = 0;
    const bool a = step(int64_t(x) - 1, y, int64_t(x) + 1, y, gx), b = step(x, int64_t(y) + 1, x, int64_t(y) - 1, gy);
    if (!a && !b) return false;
    n = {-gx, -gy, kOne};
    return true;
}

// The cosine between a slope and a light, 0 .. 256.
int64_t cosine_to(const std::array<int64_t, 3>& n, const Frame& light)
{
    const int64_t dot = n[0] * light.eye[0] + n[1] * light.eye[1] + n[2] * light.eye[2];
    if (dot <= 0) return 0;
    return std::min<int64_t>(256, (dot >> 6) / std::max<int64_t>(1, isqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2])));
}

int64_t brightness(uint32_t rgb) { return (77 * int64_t(rgb >> 16 & 255) + 151 * int64_t(rgb >> 8 & 255) + 28 * int64_t(rgb & 255)) >> 8; }

} // namespace

Frame frame_of(Angle a)
{
    if (a.turn < 0 || a.turn > 23 || a.rise < -6 || a.rise > 6) bad("an angle: turn 0 to 23, rise -6 to 6");
    const int64_t ct = cosine(a.turn), st = sine(a.turn), cr = cosine(a.rise), sr = sine(a.rise);
    return {{ct, 0, -st}, {-((st * sr) >> 14), cr, -((ct * sr) >> 14)}, {(st * cr) >> 14, sr, (ct * cr) >> 14}};
}

void View::check() const
{
    frame_of(angle);
    if (side < 1 || side > kMostSide) bad("a view of 1 to " + std::to_string(kMostSide) + " cells a side");
    const size_t n = size_t(side) * side;
    if (depth.size() != n || rgb.size() != n) bad("a view's cells are its side squared");
    for (const int32_t d : depth)
        if (d != kNone && d != kUnknown && (d < -4 * kOne || d > 4 * kOne)) bad("a depth beyond the cube");
}

View capture(const Solid& s, uint32_t side, Angle angle)
{
    View v;
    v.side = side, v.angle = angle;
    if (side < 1 || side > kMostSide) bad("a view of 1 to " + std::to_string(kMostSide) + " cells a side");
    const size_t n = size_t(side) * side;
    v.depth.assign(n, kNone), v.rgb.assign(n, 0), v.face.assign(n, 0);
    const Frame fr = frame_of(angle);
    struct Q
    {
        int64_t x, y, z; // x and y in units where a cell is 2 kOne wide
    };
    std::vector<Q> q;
    q.reserve(s.points.size());
    for (const Point& p : s.points)
    {
        for (const int32_t c : p)
            if (c < -2 * kOne || c > 2 * kOne) bad("a corner beyond twice the cube");
        q.push_back({(along(fr.right, p) + kOne) * side, (kOne - along(fr.up, p)) * side, along(fr.eye, p)});
    }
    for (size_t k = 0; k < s.faces.size(); ++k)
    {
        const Face& f = s.faces[k];
        if (f.a >= q.size() || f.b >= q.size() || f.c >= q.size()) bad("a face of a corner that is not there");
        Q a = q[f.a], b = q[f.b], c = q[f.c];
        int64_t area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (!area) continue;
        if (area < 0) std::swap(b, c), area = -area;
        const int64_t unit = 2 * kOne, most = int64_t(side) - 1;
        const int64_t x0 = std::max<int64_t>(0, floor_div(std::min({a.x, b.x, c.x}) - kOne, unit)), x1 = std::min(most, floor_div(std::max({a.x, b.x, c.x}) - kOne, unit) + 1);
        const int64_t y0 = std::max<int64_t>(0, floor_div(std::min({a.y, b.y, c.y}) - kOne, unit)), y1 = std::min(most, floor_div(std::max({a.y, b.y, c.y}) - kOne, unit) + 1);
        for (int64_t y = y0; y <= y1; ++y)
            for (int64_t x = x0; x <= x1; ++x)
            {
                const int64_t px = (2 * x + 1) * kOne, py = (2 * y + 1) * kOne;
                const int64_t wa = (b.x - px) * (c.y - py) - (b.y - py) * (c.x - px), wb = (c.x - px) * (a.y - py) - (c.y - py) * (a.x - px), wc = area - wa - wb;
                if (wa < 0 || wb < 0 || wc < 0) continue;
                const int32_t d = int32_t(a.z + floor_div((b.z - a.z) * (wb >> 8) + (c.z - a.z) * (wc >> 8), std::max<int64_t>(1, area >> 8)));
                const size_t i = size_t(y) * side + size_t(x);
                if (v.depth[i] != kNone && d <= v.depth[i]) continue;
                v.depth[i] = d, v.rgb[i] = f.rgb, v.face[i] = uint32_t(k + 1);
            }
    }
    return v;
}

Solid rebuild(std::span<const View> views, uint32_t grid, uint32_t smooth)
{
    check_views(views, grid);
    if (smooth > 20) bad("at most 20 rounds of smoothing");
    const Field F = field_of(views, grid, smooth);
    std::vector<Frame> frames;
    for (const View& v : views) frames.push_back(frame_of(v.angle));
    Solid s;
    const uint32_t n = F.n;
    // A point for every cube of eight samples that are not all on one side: the middle of where the
    // field is 0 along its edges.
    std::vector<uint32_t> id(size_t(n) * n * n, 0);
    for (uint32_t z = 0; z + 1 < n; ++z)
        for (uint32_t y = 0; y + 1 < n; ++y)
            for (uint32_t x = 0; x + 1 < n; ++x)
            {
                int64_t sum[3] = {0, 0, 0}, count = 0;
                for (uint32_t a = 0; a < 8; ++a)
                    for (uint32_t k = 0; k < 3; ++k)
                    {
                        if (a >> k & 1) continue;
                        const uint32_t b = a | 1u << k;
                        const uint32_t p[3] = {x + (a & 1), y + (a >> 1 & 1), z + (a >> 2)}, q[3] = {x + (b & 1), y + (b >> 1 & 1), z + (b >> 2)};
                        const int64_t fa = F.f[F.at(p[0], p[1], p[2])], fb = F.f[F.at(q[0], q[1], q[2])];
                        if ((fa < 0) == (fb < 0)) continue;
                        for (uint32_t j = 0; j < 3; ++j)
                        {
                            const int64_t pa = F.middle(p[j]), pb = F.middle(q[j]);
                            sum[j] += pa + (j == k ? floor_div((pb - pa) * std::abs(fa), std::abs(fa) + std::abs(fb)) : 0);
                        }
                        ++count;
                    }
                if (!count) continue;
                s.points.push_back({int32_t(floor_div(sum[0], count)), int32_t(floor_div(sum[1], count)), int32_t(floor_div(sum[2], count))});
                id[F.at(x, y, z)] = uint32_t(s.points.size());
            }
    // Two faces for every edge of the grid the surface crosses, between the four cubes round it.
    const int64_t reach = 3 * int64_t(F.cell());
    auto face = [&](uint32_t a, uint32_t b, uint32_t c) {
        const Point &pa = s.points[a - 1], &pb = s.points[b - 1], &pc = s.points[c - 1];
        const Point mid{int32_t(floor_div(int64_t(pa[0]) + pb[0] + pc[0], 3)), int32_t(floor_div(int64_t(pa[1]) + pb[1] + pc[1], 3)), int32_t(floor_div(int64_t(pa[2]) + pb[2] + pc[2], 3))};
        s.faces.push_back({a - 1, b - 1, c - 1, colour_at(views, frames, mid, normal_of(pa, pb, pc), reach)});
    };
    for (uint32_t z = 1; z + 1 < n; ++z)
        for (uint32_t y = 1; y + 1 < n; ++y)
            for (uint32_t x = 1; x + 1 < n; ++x)
                for (uint32_t k = 0; k < 3; ++k)
                {
                    for (int back = 0; back < 2; ++back)
                    {
                        // The edge from this sample onwards; and, for the first sample, the one before it.
                        uint32_t p[3] = {x, y, z};
                        if (back)
                        {
                            if (p[k] != 1) continue;
                            p[k] = 0;
                        }
                        uint32_t q[3] = {p[0], p[1], p[2]};
                        ++q[k];
                        const bool ia = F.f[F.at(p[0], p[1], p[2])] < 0, ib = F.f[F.at(q[0], q[1], q[2])] < 0;
                        if (ia == ib) continue;
                        const uint32_t u = (k + 1) % 3, w = (k + 2) % 3;
                        uint32_t c[4];
                        const int du[4] = {-1, 0, 0, -1}, dw[4] = {-1, -1, 0, 0};
                        for (int j = 0; j < 4; ++j)
                        {
                            uint32_t r[3] = {p[0], p[1], p[2]};
                            r[u] = uint32_t(int(r[u]) + du[j]), r[w] = uint32_t(int(r[w]) + dw[j]);
                            c[j] = id[F.at(r[0], r[1], r[2])];
                        }
                        if (!ia) std::swap(c[1], c[3]);
                        face(c[0], c[1], c[2]), face(c[0], c[2], c[3]);
                    }
                }
    return s;
}

Solid cubes(uint32_t grid, std::span<const uint8_t> filled, const std::function<uint32_t(uint32_t, uint8_t)>& colour)
{
    if (grid < 1 || grid > kMostGrid || filled.size() != size_t(grid) * grid * grid) bad("cubes: a cell for each of the grid's, of at most " + std::to_string(kMostGrid) + " a side");
    // As voxel_faces gives a character's cubes: the faces between a filled cell and an empty one, the
    // corners of each in one order whichever way it faces (join_voxel_faces reads them so).
    std::vector<VoxelFace> faces;
    std::vector<uint32_t> colours;
    static constexpr int kSquare[3][4][3] = {{{0, 0, 0}, {0, 1, 0}, {0, 1, 1}, {0, 0, 1}}, {{0, 0, 0}, {0, 0, 1}, {1, 0, 1}, {1, 0, 0}}, {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}};
    const int64_t g = grid;
    auto edge = [&](int64_t i) { return float(floor_div((2 * i - g) * kOne, g)); }; // the low side of cell i
    auto full = [&](int64_t x, int64_t y, int64_t z) { return x >= 0 && y >= 0 && z >= 0 && x < g && y < g && z < g && filled[size_t((z * g + y) * g + x)]; };
    for (int32_t z = 0; z < g; ++z)
        for (int32_t y = 0; y < g; ++y)
            for (int32_t x = 0; x < g; ++x)
            {
                if (!full(x, y, z)) continue;
                for (uint8_t dir = 0; dir < 6; ++dir)
                {
                    const int* v = kVoxelDirs[dir];
                    if (full(x + v[0], y + v[1], z + v[2])) continue;
                    VoxelFace f;
                    f.dir = dir;
                    const int32_t c[3] = {x, y, z};
                    const int axis = dir / 2;
                    for (int k = 0; k < 4; ++k)
                        for (int j = 0; j < 3; ++j) f.corner[k][j] = edge(int64_t(c[j]) + (j == axis ? (dir % 2 ? 0 : 1) : kSquare[axis][k][j]));
                    for (int j = 0; j < 3; ++j) f.cell[j] = c[j], f.mid[j] = float(floor_div((2 * int64_t(c[j]) + 1 - g) * kOne, g));
                    faces.push_back(f);
                    colours.push_back(to_5bits(colour(uint32_t((z * g + y) * g + x), dir)));
                }
            }
    Solid s;
    std::map<Point, uint32_t> id;
    for (const VoxelQuad& q : join_voxel_faces(faces, colours))
    {
        uint32_t c[4];
        for (int k = 0; k < 4; ++k)
        {
            const Point p{int32_t(q.corner[k][0]), int32_t(q.corner[k][1]), int32_t(q.corner[k][2])};
            const auto [it, fresh] = id.emplace(p, uint32_t(s.points.size()));
            if (fresh) s.points.push_back(p);
            c[k] = it->second;
        }
        if (q.dir % 2) std::swap(c[1], c[3]); // (anticlockwise from outside)
        s.faces.push_back({c[0], c[1], c[2], colours[q.face]});
        s.faces.push_back({c[0], c[2], c[3], colours[q.face]});
    }
    return s;
}

Solid rebuild_blocks(std::span<const View> views, uint32_t grid)
{
    check_views(views, grid);
    const Field F = field_of(views, grid, 0);
    std::vector<Frame> frames;
    for (const View& v : views) frames.push_back(frame_of(v.angle));
    const int64_t reach = 3 * int64_t(F.cell());
    std::vector<uint8_t> filled;
    filled.reserve(size_t(grid) * grid * grid);
    for (uint32_t z = 1; z <= grid; ++z)
        for (uint32_t y = 1; y <= grid; ++y)
            for (uint32_t x = 1; x <= grid; ++x) filled.push_back(F.f[F.at(x, y, z)] < 0);
    return cubes(grid, filled, [&](uint32_t i, uint8_t dir) {
        const int* v = kVoxelDirs[dir];
        const Point mid{F.middle(i % grid + 1), F.middle(i / grid % grid + 1), F.middle(i / grid / grid + 1)};
        return colour_at(views, frames, mid, {v[0], v[1], v[2]}, reach);
    });
}

View view_of_depth(std::span<const uint32_t> depth, uint32_t w, uint32_t h, uint32_t side, std::span<const uint32_t> rgb, std::span<const uint8_t> mask, bool far)
{
    const size_t n = size_t(side) * side;
    if (!w || !h || depth.size() != size_t(w) * h) bad("a depth of its cells");
    if (side < 1 || side > kMostSide || rgb.size() != n || (!mask.empty() && mask.size() != n)) bad("a view's cells are its side squared");
    // The deeper of the two sides fills the square; the picture stands in its middle, as on the line.
    const int64_t big = std::max(w, h);
    auto level = [&](int64_t x, int64_t y) -> int64_t {
        if (x < 0 || y < 0 || x >= w || y >= h) return 0;
        const uint32_t d = depth[size_t(y) * w + size_t(x)];
        if (d > 15) bad("a depth beyond 15");
        return d;
    };
    View v;
    v.side = side, v.angle = {far ? 12 : 0, 0};
    v.depth.assign(n, kNone), v.rgb.assign(rgb.begin(), rgb.end());
    for (int64_t y = 0; y < side; ++y)
        for (int64_t x = 0; x < side; ++x)
        {
            const size_t i = size_t(y * side + x);
            // This cell's middle among the depth's cells, in 1 / (2 side) of a cell.
            const int64_t unit = 2 * int64_t(side), fx = (2 * x + 1) * big - (big - w) * side, fy = (2 * y + 1) * big - (big - h) * side;
            const int64_t ox = floor_div(fx, unit), oy = floor_div(fy, unit);
            if (mask.empty() ? !level(ox, oy) : !mask[i]) continue;
            const int64_t gx = floor_div(fx - side, unit), gy = floor_div(fy - side, unit), tx = fx - side - gx * unit, ty = fy - side - gy * unit;
            int64_t sum = 0, weight = 0;
            for (int k = 0; k < 4; ++k)
            {
                const int64_t d = level(gx + (k & 1), gy + (k >> 1)), t = (k & 1 ? tx : unit - tx) * (k >> 1 ? ty : unit - ty);
                if (d) sum += t * d, weight += t;
            }
            // (nothing in reach under a mask: the nearest cell that holds something)
            for (int64_t r = 1; !weight && r <= big; ++r)
                for (int64_t qy = oy - r; qy <= oy + r; ++qy)
                    for (int64_t qx = ox - r; qx <= ox + r; ++qx)
                        if (const int64_t d = level(qx, qy)) sum += d, ++weight;
            if (!weight) v.depth[i] = kUnknown;
            else v.depth[i] = int32_t(floor_div((2 * sum - weight) * kOne, 15 * weight) - kOne);
        }
    if (far)
        for (int64_t y = 0; y < side; ++y)
        {
            // From behind: left for right, and what was far is near.
            auto row = [&](auto& c) { std::reverse(c.begin() + y * side, c.begin() + (y + 1) * side); };
            row(v.depth), row(v.rgb);
            for (int64_t x = 0; x < side; ++x)
                if (int32_t& d = v.depth[size_t(y * side + x)]; d != kNone && d != kUnknown) d = -d;
        }
    return v;
}

void part(View& front, View& back)
{
    if (front.side != back.side || back.angle.turn != (front.angle.turn + 12) % 24 || front.angle.rise || back.angle.rise) bad("two views, one from behind the other");
    const uint32_t s = front.side;
    const int32_t apart = 2 * kOne / 15; // (a step of the depth: so thin a thing still has two sides)
    for (uint32_t y = 0; y < s; ++y)
        for (uint32_t x = 0; x < s; ++x)
        {
            int32_t &a = front.depth[size_t(y) * s + x], &b = back.depth[size_t(y) * s + (s - 1 - x)];
            if (a == kNone || a == kUnknown || b == kNone || b == kUnknown || a + b >= apart) continue;
            const int32_t mid = (a - b) / 2;
            a = mid + apart / 2, b = apart / 2 - mid;
        }
}

void round_off(View& front, View& back)
{
    part(front, back);
    const int64_t s = front.side;
    auto there = [&](int64_t x, int64_t y) { return x >= 0 && y >= 0 && x < s && y < s && front.depth[size_t(y * s + x)] != kNone; };
    // Each cell's distance to the nearest that holds nothing, squared (the picture's surround is nothing):
    // down each column, then the least across each row.
    std::vector<int64_t> down(size_t(s * s)), d2(size_t(s * s));
    for (int64_t x = 0; x < s; ++x)
    {
        int64_t run = 0;
        for (int64_t y = 0; y < s; ++y) run = there(x, y) ? run + 1 : 0, down[size_t(y * s + x)] = run;
        run = 0;
        for (int64_t y = s - 1; y >= 0; --y) run = there(x, y) ? run + 1 : 0, down[size_t(y * s + x)] = std::min(down[size_t(y * s + x)], run);
    }
    for (int64_t y = 0; y < s; ++y)
        for (int64_t x = 0; x < s; ++x)
        {
            int64_t best = std::min((x + 1) * (x + 1), (s - x) * (s - x));
            for (int64_t k = 0; k < s; ++k) best = std::min(best, (x - k) * (x - k) + down[size_t(y * s + k)] * down[size_t(y * s + k)]);
            d2[size_t(y * s + x)] = there(x, y) ? best : 0;
        }
    // The widest disc over each cell: from the cells no neighbour of which is further in.
    std::vector<int64_t> widest = d2;
    for (int64_t y = 0; y < s; ++y)
        for (int64_t x = 0; x < s; ++x)
        {
            const int64_t d = d2[size_t(y * s + x)];
            bool top = d > 1;
            for (int64_t j = std::max<int64_t>(0, y - 1); top && j <= std::min(s - 1, y + 1); ++j)
                for (int64_t i = std::max<int64_t>(0, x - 1); i <= std::min(s - 1, x + 1); ++i) top = top && d2[size_t(j * s + i)] <= d;
            if (!top) continue;
            const int64_t r = isqrt(d);
            for (int64_t j = std::max<int64_t>(0, y - r); j <= std::min(s - 1, y + r); ++j)
                for (int64_t i = std::max<int64_t>(0, x - r); i <= std::min(s - 1, x + r); ++i)
                    if ((i - x) * (i - x) + (j - y) * (j - y) < d) widest[size_t(j * s + i)] = std::max(widest[size_t(j * s + i)], d);
        }
    for (int64_t y = 0; y < s; ++y)
        for (int64_t x = 0; x < s; ++x)
        {
            int32_t &a = front.depth[size_t(y * s + x)], &b = back.depth[size_t(y * s + (s - 1 - x))];
            if (a == kNone || a == kUnknown || b == kNone || b == kUnknown) continue;
            // (in 64ths of a cell; the outline runs half a cell short of the first cell outside)
            const int64_t in = isqrt(4096 * d2[size_t(y * s + x)]) - 32, r = isqrt(4096 * widest[size_t(y * s + x)]) - 32;
            const int64_t half = std::max<int64_t>(64, isqrt(std::max<int64_t>(0, in * (2 * r - in)))) * 2 * kOne / (64 * s);
            if (int64_t(a) + b <= 2 * half) continue;
            const int64_t mid = (int64_t(a) - b) / 2;
            a = int32_t(mid + half), b = int32_t(half - mid);
        }
}

Light find_light(const View& v)
{
    v.check();
    // At most about 4,096 cells, evenly spaced, so the sums stay well within 64 bits.
    const uint32_t step = std::max<uint32_t>(1, (v.side + 63) / 64);
    std::vector<std::array<int64_t, 3>> normals;
    std::vector<int64_t> light;
    for (uint32_t y = 0; y < v.side; y += step)
        for (uint32_t x = 0; x < v.side; x += step)
            if (std::array<int64_t, 3> n; slope_at(v, x, y, n)) normals.push_back(n), light.push_back(brightness(v.rgb[size_t(y) * v.side + x]));
    Light best;
    const int64_t n = int64_t(normals.size());
    int64_t sy = 0;
    for (const int64_t y : light) sy += y;
    if (n < 8) return best;
    int64_t most = 0;
    for (int32_t rise = -5; rise <= 5; ++rise)
        for (int32_t k = 0; k < 11; ++k)
        {
            const Angle a{(k + 19) % 24, rise}; // (every turn in front: 19 .. 23, 0 .. 5)
            const Frame f = frame_of(a);
            int64_t sc = 0, scc = 0, scy = 0;
            for (size_t i = 0; i < normals.size(); ++i)
            {
                const int64_t c = cosine_to(normals[i], f);
                sc += c, scc += c * c, scy += c * light[i];
            }
            const int64_t vc = n * scc - sc * sc, cy = n * scy - sc * sy;
            if (vc <= 0 || cy <= 0) continue;
            const int64_t score = cy / std::max<int64_t>(1, isqrt(vc));
            if (score <= most) continue;
            most = score;
            const int64_t strength = cy * 256 / vc; // brightness a whole cosine adds, 0 .. 255 and past
            best = {a, int32_t(std::max<int64_t>(8, (sy * 256 - strength * sc) / (n * 256))), int32_t(strength)};
        }
    if (!most) return best;
    // Held as parts of the brightest it would give, so a picture's own brightness stays out of it.
    const int64_t full = best.ambient + best.strength;
    best.ambient = int32_t(best.ambient * 256 / full), best.strength = 256 - best.ambient;
    return best;
}

std::vector<uint32_t> relight(const View& v, const Light& was, const Light& now)
{
    v.check();
    const Frame a = frame_of(was.from), b = frame_of(now.from);
    std::vector<uint32_t> out = v.rgb;
    for (uint32_t y = 0; y < v.side; ++y)
        for (uint32_t x = 0; x < v.side; ++x)
        {
            std::array<int64_t, 3> n;
            if (!slope_at(v, x, y, n)) continue;
            // (at most four times brighter where the old light hardly reached: noise is there, not colour)
            const int64_t old_light = std::max<int64_t>(64, was.ambient + was.strength * cosine_to(n, a) / 256), new_light = now.ambient + now.strength * cosine_to(n, b) / 256;
            uint32_t& c = out[size_t(y) * v.side + x];
            uint32_t made = 0;
            for (int k = 16; k >= 0; k -= 8) made |= uint32_t(std::clamp<int64_t>(int64_t(c >> k & 255) * new_light / old_light, 0, 255)) << k;
            c = made;
        }
    return out;
}

namespace {
std::string material(uint32_t rgb)
{
    static const char kHex[] = "0123456789abcdef";
    std::string s = "c";
    for (int k = 20; k >= 0; k -= 4) s += kHex[rgb >> k & 15];
    return s;
}
} // namespace

std::string obj_of(const Solid& s, const std::string& mtl_name, const std::string& note)
{
    std::string t = "# Sieve " + std::string(kViewsVersion) + ": " + note + "\n";
    if (!mtl_name.empty()) t += "mtllib " + mtl_name + "\n";
    for (const Point& p : s.points) t += "v " + fixed6(p[0], kOne) + " " + fixed6(p[1], kOne) + " " + fixed6(p[2], kOne) + "\n";
    std::map<uint32_t, std::string> by_colour;
    for (const Face& f : s.faces) by_colour[to_5bits(f.rgb)] += "f " + std::to_string(f.a + 1) + " " + std::to_string(f.b + 1) + " " + std::to_string(f.c + 1) + "\n";
    for (const auto& [c, faces] : by_colour) t += (mtl_name.empty() ? std::string() : "usemtl " + material(c) + "\n") + faces;
    return t;
}

std::string mtl_of(const Solid& s)
{
    std::set<uint32_t> colours;
    for (const Face& f : s.faces) colours.insert(to_5bits(f.rgb));
    std::string t = "# Sieve " + std::string(kViewsVersion) + "\n";
    for (const uint32_t c : colours)
        t += "newmtl " + material(c) + "\nKd " + fixed6(c >> 16 & 255, 255) + " " + fixed6(c >> 8 & 255, 255) + " " + fixed6(c & 255, 255) + "\n";
    return t;
}

size_t open_edges(const Solid& s)
{
    std::map<std::pair<uint32_t, uint32_t>, int64_t> n;
    for (const Face& f : s.faces)
        for (const auto& [a, b] : {std::pair{f.a, f.b}, {f.b, f.c}, {f.c, f.a}}) a < b ? ++n[{a, b}] : --n[{b, a}];
    size_t open = 0;
    for (const auto& [e, k] : n) open += k != 0;
    return open;
}

} // namespace sieve::views
