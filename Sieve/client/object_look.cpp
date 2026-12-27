// Sieve hallway — how things are drawn when Wireframe is off (object_look.hpp).
#include "object_look.hpp"

#include "cli/dictionaries.hpp"
#include "mesh.hpp"
#include "sieve/character_voxels.hpp"
#include "sieve/paths.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace hallway {

namespace fs = std::filesystem;
namespace views = sieve::views;

namespace {
int g_drawing = kObjectModels;
std::string g_detail = "medium";
uint32_t g_version = 0;

// A mesh in views-v1's cube: its middle at the middle, its radius just inside it.
views::Solid solid_in_cube(const Mesh& m, Vec3 middle, float radius, float within)
{
    views::Solid s;
    s.points.reserve(m.tris.size() * 3), s.faces.reserve(m.tris.size());
    for (const MeshTri& t : m.tris)
    {
        const uint32_t base = uint32_t(s.points.size());
        for (const Vec3& p : t.p)
        {
            const Vec3 q = (p - middle) * (within * float(views::kOne) / radius);
            s.points.push_back({int32_t(std::lround(q.x)), int32_t(std::lround(q.y)), int32_t(std::lround(q.z))});
        }
        // (kd as eight bits; a textured face takes its picture's mean)
        s.faces.push_back({base, base + 1, base + 2, (t.texture >= 0 ? m.textures[size_t(t.texture)]->mean : argb_of(t.kd)) & 0xFFFFFFu});
    }
    return s;
}

Vec3 middle_of(const Mesh& m) { return (m.lo + m.hi) * 0.5f; }
float radius_of(const Mesh& m)
{
    float r = 1e-6f;
    const Vec3 c = middle_of(m);
    for (const MeshTri& t : m.tris)
        for (const Vec3& p : t.p) r = std::max(r, std::sqrt(dot(p - c, p - c)));
    return r;
}
} // namespace

void set_object_look(int drawing, const std::string& detail)
{
    g_drawing = std::clamp(drawing, 0, kObjectDrawings - 1);
    if (detail == g_detail) return;
    g_detail = detail;
    ++g_version;
}
int object_drawing() { return g_drawing; }
const std::string& object_detail() { return g_detail; }
uint32_t object_detail_version() { return g_version; }

std::vector<std::string> object_details()
{
    std::vector<std::string> packs;
    std::error_code ec;
    for (const fs::directory_entry& e : fs::directory_iterator(sieve::cli::find_data_folder("packs"), ec))
        if (e.is_directory(ec) && fs::is_regular_file(e.path() / "pack.ini", ec)) packs.push_back(sieve::u8(e.path().filename()));
    std::sort(packs.begin(), packs.end());
    packs.insert(packs.begin(), "medium");
    return packs;
}

PaneSet::PaneSet(const Mesh& m) : mesh_(&m), middle_(middle_of(m)), radius_(radius_of(m)), solid_(solid_in_cube(m, middle_, radius_, 0.97f)) {}

const Pane& PaneSet::towards(Vec3 d)
{
    const float flat = std::sqrt(d.x * d.x + d.z * d.z), step = 3.14159265f / 12;
    const int rise = std::clamp(int(std::lround(std::atan2(d.y, flat) / step)), -6, 6);
    const int turn = std::abs(rise) == 6 ? 0 : (int(std::lround(std::atan2(d.x, d.z) / step)) + 24) % 24;
    const auto it = panes_.find({turn, rise});
    if (it != panes_.end()) return it->second;
    const views::View v = views::capture(solid_, kPaneSide, {turn, rise});
    const views::Frame f = views::frame_of({turn, rise});
    Pane p;
    for (size_t k = 0; k < 3; ++k)
        p.right[k] = float(f.right[k]) / views::kOne, p.up[k] = float(f.up[k]) / views::kOne, p.eye[k] = float(f.eye[k]) / views::kOne;
    p.cells.resize(v.depth.size());
    for (size_t i = 0; i < p.cells.size(); ++i)
    {
        if (!v.face[i]) continue;
        PaneCell& c = p.cells[i];
        const MeshTri& t = mesh_->tris[v.face[i] - 1];
        c.lift = float(v.depth[i]) / views::kOne;
        const float cx = (2 * float(i % kPaneSide) + 1) / kPaneSide - 1, cy = 1 - (2 * float(i / kPaneSide) + 1) / kPaneSide, half = 1.0f / kPaneSide;
        p.lo = {std::min(p.lo[0], cx - half), std::min(p.lo[1], cy - half), std::min(p.lo[2], c.lift - half)};
        p.hi = {std::max(p.hi[0], cx + half), std::max(p.hi[1], cy + half), std::max(p.hi[2], c.lift + half)};
        c.n[0] = t.n.x, c.n[1] = t.n.y, c.n[2] = t.n.z;
        c.rgb = v.rgb[i];
        if (t.texture < 0) continue;
        // The texture where this cell's middle meets the face: its place among the face's corners.
        const Vec3 at = middle_ + (Vec3{p.right[0], p.right[1], p.right[2]} * cx + Vec3{p.up[0], p.up[1], p.up[2]} * cy + Vec3{p.eye[0], p.eye[1], p.eye[2]} * c.lift) * (radius_ / 0.97f);
        const Vec3 e1 = t.p[1] - t.p[0], e2 = t.p[2] - t.p[0], q = at - t.p[0];
        const float a = dot(e1, e1), b = dot(e1, e2), g = dot(e2, e2), d1 = dot(q, e1), d2 = dot(q, e2), det = a * g - b * b;
        if (std::fabs(det) < 1e-20f) continue;
        const float w1 = std::clamp((d1 * g - d2 * b) / det, 0.0f, 1.0f), w2 = std::clamp((d2 * a - d1 * b) / det, 0.0f, 1.0f);
        c.rgb = mesh_->textures[size_t(t.texture)]->at(t.uv[0][0] + (t.uv[1][0] - t.uv[0][0]) * w1 + (t.uv[2][0] - t.uv[0][0]) * w2,
                                                       t.uv[0][1] + (t.uv[1][1] - t.uv[0][1]) * w1 + (t.uv[2][1] - t.uv[0][1]) * w2,
                                                       t.texels * 2 * radius_ / kPaneSide) & 0xFFFFFFu;
    }
    return panes_.emplace(std::pair{turn, rise}, std::move(p)).first->second;
}

PaneSet& panes_of(const Mesh& m)
{
    if (!m.looks.panes) m.looks.panes = std::make_shared<PaneSet>(m);
    return *m.looks.panes;
}

const Mesh& blocks_of(const Mesh& m)
{
    if (!m.looks.blocks)
    {
        // The model's longest way fills the grid. A voxel is there wherever the model's surface passes
        // through it, so nothing is lost for being thin (a case's back, a disc); what the surface closes
        // in is filled too, as no one sees it. Each side of a voxel takes the colour of the surface in it
        // that faces that way the most.
        constexpr int G = int(kBlockGrid);
        const Vec3 c = middle_of(m), size = m.hi - m.lo;
        const float half = std::max({size.x, size.y, size.z, 1e-6f}) / 2, cell = 2 * half / G;
        struct Side
        {
            float facing = -2;
            float sum[3] = {0, 0, 0};
            uint32_t count = 0;
        };
        std::vector<uint8_t> filled(size_t(G * G * G), 0);
        std::vector<std::array<Side, 6>> sides(filled.size());
        for (const MeshTri& t : m.tris)
        {
            const Vec3 e1 = t.p[1] - t.p[0], e2 = t.p[2] - t.p[0], e3 = t.p[2] - t.p[1];
            const int n = std::clamp(int(std::ceil(std::sqrt(std::max({dot(e1, e1), dot(e2, e2), dot(e3, e3)})) / (cell * 0.4f))), 1, 8 * G);
            for (int i = 0; i < n; ++i)
                for (int j = 0; i + j < n; ++j)
                {
                    const float u = (float(i) + 1.0f / 3) / float(n), v = (float(j) + 1.0f / 3) / float(n);
                    // (just inside the surface: a face on the line between two voxels is its own side's)
                    const Vec3 at = (t.p[0] + e1 * u + e2 * v - t.n * (cell * 0.02f) - c) * (1 / cell);
                    auto k = [&](float x) { return std::clamp(int(std::floor(x + G * 0.5f)), 0, G - 1); };
                    const size_t id = size_t((k(at.z) * G + k(at.y)) * G + k(at.x));
                    filled[id] = 1;
                    const uint32_t rgb = t.texture < 0 ? argb_of(t.kd) : m.textures[size_t(t.texture)]->at(t.uv[0][0] + (t.uv[1][0] - t.uv[0][0]) * u + (t.uv[2][0] - t.uv[0][0]) * v,
                                                                                                         t.uv[0][1] + (t.uv[1][1] - t.uv[0][1]) * u + (t.uv[2][1] - t.uv[0][1]) * v, t.texels * cell);
                    for (size_t d = 0; d < 6; ++d)
                    {
                        const int* w = sieve::kVoxelDirs[d];
                        const float facing = t.n.x * float(w[0]) + t.n.y * float(w[1]) + t.n.z * float(w[2]);
                        Side& s = sides[id][d];
                        if (facing < s.facing - 0.05f) continue;
                        if (facing > s.facing + 0.05f) s = {facing, {0, 0, 0}, 0};
                        for (int q = 0; q < 3; ++q) s.sum[q] += float(rgb >> (16 - 8 * q) & 255);
                        ++s.count;
                    }
                }
        }
        // What the outside cannot reach is inside.
        std::vector<uint8_t> outside(filled.size(), 0);
        std::vector<int> next;
        auto reach = [&](int x, int y, int z) {
            if (x < 0 || y < 0 || z < 0 || x >= G || y >= G || z >= G) return;
            const int id = (z * G + y) * G + x;
            if (!filled[size_t(id)] && !outside[size_t(id)]) outside[size_t(id)] = 1, next.push_back(id);
        };
        for (int a = 0; a < G; ++a)
            for (int b = 0; b < G; ++b)
                for (const int e : {0, G - 1}) reach(e, a, b), reach(a, e, b), reach(a, b, e);
        while (!next.empty())
        {
            const int id = next.back();
            next.pop_back();
            for (const auto& w : sieve::kVoxelDirs) reach(id % G + w[0], id / G % G + w[1], id / G / G + w[2]);
        }
        for (size_t i = 0; i < filled.size(); ++i) filled[i] = !outside[i];
        const views::Solid b = views::cubes(kBlockGrid, filled, [&](uint32_t i, uint8_t d) {
            const Side& s = sides[i][d];
            uint32_t rgb = 0;
            for (int q = 0; q < 3; ++q) rgb = rgb << 8 | uint32_t(s.sum[q] / float(std::max(1u, s.count)));
            return rgb;
        });
        auto out = std::make_shared<Mesh>();
        out->source = m.source + " (voxels)";
        const float k = half / float(views::kOne);
        for (const views::Face& f : b.faces)
        {
            MeshTri t;
            const uint32_t id[3] = {f.a, f.b, f.c};
            for (size_t j = 0; j < 3; ++j)
            {
                const views::Point& p = b.points[id[j]];
                t.p[j] = c + Vec3{float(p[0]), float(p[1]), float(p[2])} * k;
            }
            t.n = normalize(cross(t.p[1] - t.p[0], t.p[2] - t.p[0]));
            t.kd = {float(f.rgb >> 16 & 255) / 255.0f, float(f.rgb >> 8 & 255) / 255.0f, float(f.rgb & 255) / 255.0f, 1};
            out->tris.push_back(t);
        }
        if (!out->tris.empty()) fit_bounds(*out);
        m.looks.blocks = out;
    }
    return m.looks.blocks->tris.empty() ? m : *m.looks.blocks;
}

bool pane_far(float radius, float depth, float focal) { return depth > 0 && 2 * radius * focal / depth <= float(kPaneSide) / 2; }

} // namespace hallway
