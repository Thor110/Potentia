// Sieve — the depth models' training pairs (sieve/depth_pairs.hpp), as tools/build_depth_pairs.py
// draws them. That program's whole numbers have no limit; here every product that could pass 64 bits is
// compared without being worked out (less, below) or worked out in two halves (Wide).
#include "sieve/depth_pairs.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace sieve::depth {

namespace {

constexpr int64_t kSide = 10, kBall = 1 << 12;
constexpr std::array<std::array<int64_t, 2>, 12> kTwelve = {{{1000, 0}, {866, 500}, {500, 866}, {0, 1000}, {-500, 866}, {-866, 500},
                                                             {-1000, 0}, {-866, -500}, {-500, -866}, {0, -1000}, {500, -866}, {866, -500}}};

struct Draws
{
    diffusion::SplitMix g;
    int64_t between(int64_t lo, int64_t hi) { return lo + int64_t(g.next() % uint64_t(hi - lo + 1)); }
};

int64_t floor_div(int64_t a, int64_t b) // b > 0
{
    const int64_t q = a / b;
    return a % b < 0 ? q - 1 : q;
}

int64_t root(int64_t n) // the whole part of its square root
{
    int64_t r = 0;
    for (int64_t bit = int64_t(1) << 30; bit; bit >>= 1)
        if ((r + bit) * (r + bit) <= n) r += bit;
    return r;
}

// a / b < c / d, for b and d above 0: whole parts first, then what is left turned over.
bool less(int64_t a, int64_t b, int64_t c, int64_t d)
{
    for (;;)
    {
        const int64_t p = floor_div(a, b), q = floor_div(c, d);
        if (p != q) return p < q;
        const int64_t r = a - p * b, s = c - q * d;
        if (!r || !s) return !r && s;
        // r / b < s / d where d / s < b / r
        a = d, c = b, b = s, d = r;
    }
}

struct Wide
{
    uint64_t hi = 0, lo = 0;
    static Wide times(uint64_t a, uint64_t b)
    {
        const uint64_t al = a & 0xFFFFFFFFu, ah = a >> 32, bl = b & 0xFFFFFFFFu, bh = b >> 32;
        const uint64_t ll = al * bl, m = ah * bl + (ll >> 32), n = al * bh + (m & 0xFFFFFFFFu);
        return {ah * bh + (m >> 32) + (n >> 32), n << 32 | (ll & 0xFFFFFFFFu)};
    }
    bool operator<=(const Wide& o) const { return hi != o.hi ? hi < o.hi : lo <= o.lo; }
};

using Vec = std::array<int64_t, 3>;
int64_t dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

struct Plane
{
    Vec n;
    int64_t d;
};
struct Part
{
    std::vector<Plane> planes; // the points on the near side of them all; none: a ball
    Vec centre{};
    int64_t r = 0;
};

void slab(Part& p, size_t axis, int64_t lo, int64_t hi)
{
    Vec n{}, m{};
    n[axis] = 1, m[axis] = -1;
    p.planes.push_back({n, hi}), p.planes.push_back({m, -lo});
}

Part block(int64_t a, int64_t b, int64_t c)
{
    Part p;
    slab(p, 0, -a, a), slab(p, 1, -b, b), slab(p, 2, -c, c);
    return p;
}

Part box(Draws& g)
{
    const int64_t lo = kBall * 3 / 10, hi = kBall * 57 / 100;
    const int64_t a = g.between(lo, hi), b = g.between(lo, hi), c = g.between(lo, hi);
    return block(a, b, c);
}

Part ball(int64_t x, int64_t r)
{
    Part p;
    p.centre = {x, 0, 0}, p.r = r;
    return p;
}

Part pointed(Draws& g, size_t step)
{
    const int64_t r = g.between(kBall * 45 / 100, kBall * 6 / 10), h = g.between(kBall * 4 / 10, kBall * 7 / 10);
    Part p;
    p.planes.push_back({{0, 0, -1}, h});
    for (size_t i = 0; i < 12; i += step)
    {
        const auto [c, s] = kTwelve[i];
        const int64_t k = root(c * c + s * s);
        p.planes.push_back({{2 * h * c, 2 * h * s, r * k}, h * r * k});
    }
    return p;
}

std::vector<Part> solid_of(Draws& g, uint64_t kind)
{
    switch (kind)
    {
    case 0: return {box(g)};
    case 1: return {ball(0, g.between(kBall * 5 / 10, kBall * 95 / 100))};
    case 2:
    {
        const int64_t r = g.between(kBall * 3 / 10, kBall * 65 / 100), h = g.between(kBall * 3 / 10, kBall * 7 / 10);
        Part p;
        for (const auto& [c, s] : kTwelve) p.planes.push_back({{c, s, 0}, root(c * c + s * s) * r});
        slab(p, 2, -h, h);
        return {p};
    }
    case 3: return {pointed(g, 1)};
    case 4: return {pointed(g, 3)};
    case 5:
    {
        Part p = box(g);
        p.planes.push_back({{p.planes[2].d, p.planes[0].d, 0}, 0});
        return {p};
    }
    case 6:
    {
        const int64_t a = g.between(kBall * 45 / 100, kBall * 57 / 100), t = g.between(kBall * 15 / 100, kBall * 3 / 10), c = g.between(kBall * 2 / 10, kBall * 5 / 10);
        Part p, q;
        slab(p, 0, -a, a), slab(p, 1, -a, -a + 2 * t), slab(p, 2, -c, c);
        slab(q, 0, -a, -a + 2 * t), slab(q, 1, -a, a), slab(q, 2, -c, c);
        return {p, q};
    }
    case 7:
    {
        const int64_t d = g.between(kBall * 7 / 10, kBall * 95 / 100);
        Part p;
        for (int64_t i = -1; i <= 1; i += 2)
            for (int64_t j = -1; j <= 1; j += 2)
                for (int64_t k = -1; k <= 1; k += 2) p.planes.push_back({{i, j, k}, d});
        return {p};
    }
    default:
    {
        const int64_t r = g.between(kBall * 25 / 100, kBall * 4 / 10), x = g.between(kBall * 4 / 10, kBall * 55 / 100), t = r / 2;
        return {ball(x, r), ball(-x, r), block(x, t, t)};
    }
    }
}

struct Hit
{
    int64_t near_z = 0, far_z = 0;
    Vec normal{};
};

std::optional<Hit> hit(const Part& p, int64_t x, int64_t y)
{
    if (p.planes.empty())
    {
        const int64_t dx = x - p.centre[0], dy = y - p.centre[1], h = p.r * p.r - dx * dx - dy * dy;
        if (h < 0) return std::nullopt;
        const int64_t up = root(h);
        return Hit{p.centre[2] + up, p.centre[2] - up, {dx, dy, up}};
    }
    int64_t fn = 0, fd = 0, bn = 0, bd = 0; // fractions, their lower parts above 0 once found
    Hit out;
    for (const Plane& q : p.planes)
    {
        const int64_t e = q.d - q.n[0] * x - q.n[1] * y, nz = q.n[2];
        if (!nz)
        {
            if (e < 0) return std::nullopt;
        }
        else if (nz > 0)
        {
            if (!fd || less(e, nz, fn, fd)) fn = e, fd = nz, out.normal = q.n;
        }
        else if (!bd || less(bn, bd, -e, -nz)) bn = -e, bd = -nz;
    }
    if (less(fn, fd, bn, bd)) return std::nullopt;
    out.near_z = floor_div(fn, fd), out.far_z = floor_div(bn, bd);
    return out;
}

// What stands behind: a shade for each cell.
std::vector<uint32_t> ground(Draws& g)
{
    const uint64_t kind = g.g.next() % 4;
    const int64_t a = g.between(0, 15), b = g.between(0, 15), at = g.between(4, 8);
    std::vector<uint32_t> out;
    for (int64_t r = 0; r < kSide; ++r)
        for (int64_t c = 0; c < kSide; ++c)
            out.push_back(uint32_t(kind == 0 ? a : kind == 1 ? (a * (kSide - 1 - r) + b * r) / (kSide - 1) : kind == 2 ? (r < at ? a : b) : std::min<int64_t>(15, a + int64_t(g.g.next() % 3))));
    return out;
}

Pair draw(Draws& g, const PairPlan& plan)
{
    const uint64_t first = plan.kinds == PairPlan::Kinds::KeptBack ? 7 : 0, kinds = plan.kinds == PairPlan::Kinds::Shown ? 7 : plan.kinds == PairPlan::Kinds::KeptBack ? 2 : 9;
    std::vector<Part> parts = solid_of(g, first + g.g.next() % kinds);
    // Turned: a whole-number matrix that is a turn scaled by s, from a random quaternion.
    int64_t a, b, c, d, s;
    do
    {
        a = g.between(-15, 15), b = g.between(-15, 15), c = g.between(-15, 15), d = g.between(-15, 15);
        s = a * a + b * b + c * c + d * d;
    } while (s < 25 || s > 225);
    const Vec m[3] = {{a * a + b * b - c * c - d * d, 2 * (b * c - a * d), 2 * (b * d + a * c)},
                      {2 * (b * c + a * d), a * a - b * b + c * c - d * d, 2 * (c * d - a * b)},
                      {2 * (b * d - a * c), 2 * (c * d + a * b), a * a - b * b - c * c + d * d}};
    auto turned = [&](const Vec& v) { return Vec{dot(m[0], v), dot(m[1], v), dot(m[2], v)}; };
    for (Part& p : parts)
    {
        for (Plane& q : p.planes) q = {turned(q.n), q.d * s};
        const Vec at = turned(p.centre);
        p.centre = {floor_div(at[0], s), floor_div(at[1], s), floor_div(at[2], s)};
    }
    Vec light{-1, 1, 2};
    int64_t low = 4, high = 15;
    if (plan.any_light)
    {
        light[0] = g.between(-3, 3), light[1] = g.between(-3, 3), light[2] = g.between(1, 3);
        low = g.between(1, 5), high = g.between(9, 15);
    }
    const std::vector<uint32_t> behind = plan.any_ground ? ground(g) : std::vector<uint32_t>(size_t(kSide * kSide), 0);
    Pair out;
    for (int64_t row = 0; row < kSide; ++row)
        for (int64_t col = 0; col < kSide; ++col)
        {
            const int64_t x = floor_div((2 * col + 1 - kSide) * kBall, kSide), y = floor_div((kSide - 2 * row - 1) * kBall, kSide);
            std::optional<Hit> top;
            int64_t far_z = INT64_MAX;
            for (const Part& p : parts)
                if (const auto h = hit(p, x, y))
                {
                    if (!top || h->near_z > top->near_z) top = h;
                    far_z = std::min(far_z, h->far_z);
                }
            if (!top)
            {
                out.picture.push_back(behind[size_t(row * kSide + col)]);
                out.depth.push_back(0);
                continue;
            }
            const int64_t lit = std::max<int64_t>(0, dot(top->normal, light)), up = high - low;
            // The cosine over 0 .. up, to the nearest: twice it, rounded down, is the largest k with
            // k^2 |n|^2 |light|^2 <= 4 up^2 lit^2.
            const uint64_t nn = uint64_t(dot(top->normal, top->normal)), ll = uint64_t(dot(light, light));
            int64_t k = 0;
            if (nn)
                while (k < 2 * up && Wide::times(nn, uint64_t((k + 1) * (k + 1)) * ll) <= Wide::times(uint64_t(lit), uint64_t(lit) * uint64_t(4 * up * up))) ++k;
            out.picture.push_back(uint32_t(low + std::min(up, (k + 1) / 2)));
            const int64_t z = plan.far_side ? far_z : top->near_z;
            out.depth.push_back(uint32_t(1 + std::clamp<int64_t>(floor_div((z + kBall) * 15, 2 * kBall), 0, 14)));
        }
    return out;
}

} // namespace

std::vector<Pair> draw_pairs(const PairPlan& plan)
{
    Draws g{diffusion::SplitMix(plan.seed)};
    std::vector<Pair> out;
    out.reserve(plan.count);
    while (out.size() < plan.count) out.push_back(draw(g, plan));
    return out;
}

} // namespace sieve::depth
