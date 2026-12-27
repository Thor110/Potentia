// Sieve hallway — loading the models drawn with Wireframe off, and drawing them.
//
// Two halves, and they have little to do with each other. The first reads Wavefront .obj and .mtl
// files by hand, since the only thing wanted from them is flat-coloured triangles, and builds the
// derived meshes the corridor needs: a mirror image for the right wall, a half cut away for the
// binary line's missing side, and a plain box.
//
// The second is MeshBatch, a small depth-buffered rasteriser written because SDL's renderer keeps
// no depth buffer, so triangles handed to it would simply paint over one another in the order they
// arrived. Triangles are gathered in view space, clipped against the near plane (a triangle that
// crosses it becomes one or two that do not), projected, and then filled a band of scanlines at a
// time against a depth buffer of the same size as the window. Nothing here is fast by the
// standards of a GPU; it is here so that the hallway runs with no graphics driver worth the name,
// which is also why the wireframe remains the default.
#include "mesh.hpp"
#include "gpu_memory.hpp"

#include "cli/dictionaries.hpp"
#include "cli/image_io.hpp"
#include "sieve/importers.hpp"
#include "sieve/paths.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <utility>

namespace hallway {

namespace fs = std::filesystem;

namespace {

struct Material
{
    SDL_FColor kd{0.5f, 0.5f, 0.5f, 1.0f};
    std::string picture; // map_Kd's file
};

std::map<std::string, Material> read_mtl(std::istream& in)
{
    std::map<std::string, Material> out;
    std::string line, current;
    while (std::getline(in, line))
    {
        std::istringstream ss(line);
        std::string key;
        ss >> key;
        if (key == "newmtl") ss >> current;
        else if (key == "Kd" && !current.empty())
        {
            float r = 0.5f, g = 0.5f, b = 0.5f;
            ss >> r >> g >> b;
            out[current].kd = {std::clamp(r, 0.0f, 1.0f), std::clamp(g, 0.0f, 1.0f), std::clamp(b, 0.0f, 1.0f), 1.0f};
        }
        else if (key == "map_Kd" && !current.empty())
        {
            std::string name;
            std::getline(ss >> std::ws, name);
            while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
            out[current].picture = name;
        }
    }
    return out;
}

// An .obj index: 1-based, or negative counting back from the end.
int resolve(int i, size_t n) { return i > 0 ? i - 1 : int(n) + i; }

} // namespace

Texture::Texture(const sieve::RgbaImage& p)
{
    Level l;
    l.width = std::max(1u, p.width), l.height = std::max(1u, p.height);
    l.argb.assign(size_t(l.width) * l.height, mean);
    for (size_t i = 0; i < l.argb.size() && 4 * i + 3 < p.rgba.size(); ++i)
        l.argb[i] = 0xFF000000u | uint32_t(p.rgba[4 * i]) << 16 | uint32_t(p.rgba[4 * i + 1]) << 8 | p.rgba[4 * i + 2];
    levels.push_back(std::move(l));
    while (levels.back().width > 1 || levels.back().height > 1)
    {
        const Level& a = levels.back();
        Level b;
        b.width = std::max(1u, a.width / 2), b.height = std::max(1u, a.height / 2);
        for (uint32_t y = 0; y < b.height; ++y)
            for (uint32_t x = 0; x < b.width; ++x)
            {
                uint32_t sum[3] = {2, 2, 2};
                for (uint32_t k = 0; k < 4; ++k)
                {
                    const uint32_t c = a.argb[size_t(std::min(a.height - 1, 2 * y + (k >> 1))) * a.width + std::min(a.width - 1, 2 * x + (k & 1))];
                    sum[0] += c >> 16 & 255, sum[1] += c >> 8 & 255, sum[2] += c & 255;
                }
                b.argb.push_back(0xFF000000u | sum[0] / 4 << 16 | sum[1] / 4 << 8 | sum[2] / 4);
            }
        levels.push_back(std::move(b));
    }
    mean = levels.back().argb[0];
}

namespace {
// `texture_of` gives a material's picture, or null (then its Kd is used).
std::shared_ptr<const Mesh> read_obj_with(std::istream& in, const std::string& source, const std::function<std::string(const std::string&)>& mtl_text, size_t max_tris,
                                          const std::function<std::shared_ptr<const Texture>(const std::string&)>& texture_of);

// A texture's picture: a file of its name beside the .mtl, of at most 32 MiB, or in a folder under it.
constexpr uint64_t kTextureRoof = uint64_t(32) << 20;
std::shared_ptr<const Texture> read_texture(const fs::path& folder, const std::string& name)
{
    std::error_code ec;
    const fs::path f = folder / sieve::from_u8(name);
    if (!sieve::import_uri_is_local(name) || !fs::is_regular_file(f, ec) || fs::file_size(f, ec) > kTextureRoof) return nullptr;
    try
    {
        std::ifstream in(f, std::ios::binary);
        const std::vector<uint8_t> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        return std::make_shared<const Texture>(sieve::cli::decode_image_frames(raw.data(), raw.size(), name, nullptr, true).at(0));
    }
    catch (const std::exception&)
    {
        return nullptr;
    }
}
} // namespace

std::shared_ptr<const Mesh> load_obj(const fs::path& path)
{
    std::ifstream in(path);
    if (!in) return nullptr;
    return read_obj_with(
        in, path.string(),
        [&](const std::string& name) {
            std::ifstream m(path.parent_path() / fs::path(name));
            std::stringstream t;
            t << m.rdbuf();
            return t.str();
        },
        SIZE_MAX, [&](const std::string& name) { return read_texture(path.parent_path(), name); });
}

// Reading stops once the mesh has more than `max_tris` triangles, and what was read so far is
// returned: the caller, finding more than its limit, refuses it as it would the whole. A long face
// line fans into a triangle for every two bytes or so, so a file under an import's 64 MiB would
// otherwise make tens of millions of triangles (2 GB) before it was refused (review 5).
std::shared_ptr<const Mesh> read_obj(std::istream& in, const std::string& source, const std::function<std::string(const std::string&)>& mtl_text, size_t max_tris)
{
    return read_obj_with(in, source, mtl_text, max_tris, {});
}

namespace {
std::shared_ptr<const Mesh> read_obj_with(std::istream& in, const std::string& source, const std::function<std::string(const std::string&)>& mtl_text, size_t max_tris,
                                          const std::function<std::shared_ptr<const Texture>(const std::string&)>& texture_of)
{
    auto mesh = std::make_shared<Mesh>();
    mesh->source = source;
    std::vector<Vec3> v, vn;
    std::vector<std::array<float, 2>> vt;
    std::map<std::string, Material> materials;
    std::map<std::string, int> textures; // by file name: its place in mesh->textures, -1 where it cannot be read
    int texture = -1;
    SDL_FColor kd{0.6f, 0.6f, 0.6f, 1.0f};
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream ss(line);
        std::string key;
        ss >> key;
        if (key == "v")
        {
            Vec3 p;
            ss >> p.x >> p.y >> p.z;
            v.push_back(p);
        }
        else if (key == "vt")
        {
            std::array<float, 2> c{0, 0};
            ss >> c[0] >> c[1];
            vt.push_back(c);
        }
        else if (key == "vn")
        {
            Vec3 n;
            ss >> n.x >> n.y >> n.z;
            vn.push_back(n);
        }
        else if (key == "mtllib")
        {
            std::string name;
            std::getline(ss >> std::ws, name);
            while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
            std::istringstream mtl(mtl_text(name));
            for (auto& [k, m] : read_mtl(mtl)) materials[k] = m;
        }
        else if (key == "usemtl")
        {
            std::string name;
            ss >> name;
            const auto it = materials.find(name);
            kd = it == materials.end() ? SDL_FColor{0.6f, 0.6f, 0.6f, 1.0f} : it->second.kd;
            texture = -1;
            if (it != materials.end() && !it->second.picture.empty() && texture_of)
            {
                const auto [at, fresh] = textures.emplace(it->second.picture, -1);
                if (fresh)
                    if (auto t = texture_of(it->second.picture)) at->second = int(mesh->textures.size()), mesh->textures.push_back(std::move(t));
                texture = at->second;
            }
        }
        else if (key == "f")
        {
            std::vector<int> pi, ni, ti;
            std::string tok;
            while (ss >> tok)
            {
                // v, v/vt, v//vn or v/vt/vn
                int a = 0, c = 0, b = 0;
                const size_t s1 = tok.find('/');
                try
                {
                    a = std::stoi(tok.substr(0, s1));
                    if (s1 != std::string::npos)
                    {
                        const size_t s2 = tok.find('/', s1 + 1);
                        if (s2 != std::string::npos && s2 + 1 < tok.size()) c = std::stoi(tok.substr(s2 + 1));
                        if (texture >= 0 && s1 + 1 < tok.size() && s2 != s1 + 1) b = std::stoi(tok.substr(s1 + 1));
                    }
                }
                catch (...)
                {
                    pi.clear();
                    break;
                }
                pi.push_back(resolve(a, v.size()));
                ni.push_back(c ? resolve(c, vn.size()) : -1);
                ti.push_back(b ? resolve(b, vt.size()) : -1);
            }
            bool ok = pi.size() >= 3;
            for (int i : pi) ok = ok && i >= 0 && size_t(i) < v.size();
            if (!ok) continue;
            for (size_t k = 1; k + 1 < pi.size(); ++k)
            {
                MeshTri t;
                t.p[0] = v[size_t(pi[0])];
                t.p[1] = v[size_t(pi[k])];
                t.p[2] = v[size_t(pi[k + 1])];
                // The face's own normal, turned to agree with the file's vertex normal if it has one.
                Vec3 n = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
                if (dot(n, n) < 1e-12f) continue;
                n = normalize(n);
                if (ni[0] >= 0 && size_t(ni[0]) < vn.size() && dot(n, vn[size_t(ni[0])]) < 0) n = n * -1.0f;
                t.n = n;
                t.kd = kd;
                const int on[3] = {ti[0], ti[k], ti[k + 1]};
                if (texture >= 0 && std::all_of(on, on + 3, [&](int i) { return i >= 0 && size_t(i) < vt.size(); }))
                {
                    t.texture = texture;
                    for (int i = 0; i < 3; ++i) t.uv[i][0] = vt[size_t(on[i])][0], t.uv[i][1] = vt[size_t(on[i])][1];
                    // Its pixels over the face, against the face: the root of one area over the other.
                    const Texture::Level& L = mesh->textures[size_t(texture)]->levels[0];
                    const float painted = std::fabs((t.uv[1][0] - t.uv[0][0]) * (t.uv[2][1] - t.uv[0][1]) - (t.uv[2][0] - t.uv[0][0]) * (t.uv[1][1] - t.uv[0][1]));
                    const Vec3 area = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
                    t.texels = std::sqrt(painted * float(L.width) * float(L.height) / std::sqrt(dot(area, area)));
                }
                mesh->tris.push_back(t);
                if (mesh->tris.size() > max_tris) break;
            }
            if (mesh->tris.size() > max_tris) break;
        }
    }
    if (mesh->tris.empty()) return nullptr;
    fit_bounds(*mesh);
    return mesh;
}
} // namespace

std::shared_ptr<const Mesh> read_obj(std::istream& in, const std::string& source, const std::function<std::string(const std::string&)>& mtl_text)
{
    return read_obj(in, source, mtl_text, SIZE_MAX);
}

void fit_bounds(Mesh& mesh)
{
    mesh.lo = {1e9f, 1e9f, 1e9f};
    mesh.hi = {-1e9f, -1e9f, -1e9f};
    for (const MeshTri& t : mesh.tris)
        for (const Vec3& v : t.p)
        {
            mesh.lo = {std::min(mesh.lo.x, v.x), std::min(mesh.lo.y, v.y), std::min(mesh.lo.z, v.z)};
            mesh.hi = {std::max(mesh.hi.x, v.x), std::max(mesh.hi.y, v.y), std::max(mesh.hi.z, v.z)};
        }
}

fs::path mesh_folder() { return sieve::cli::find_data_folder("meshes"); }

FaceRect load_face_rect(const std::string& medium)
{
    FaceRect r;
    std::ifstream in(mesh_folder() / "faces.ini");
    std::string line, section;
    while (std::getline(in, line))
    {
        if (const size_t c = line.find(';'); c != std::string::npos) line.erase(c);
        const size_t a = line.find_first_not_of(" \t\r"), b = line.find_last_not_of(" \t\r");
        if (a == std::string::npos) continue;
        line = line.substr(a, b - a + 1);
        if (line.front() == '[' && line.back() == ']')
        {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        const size_t eq = line.find('=');
        if (section != medium || eq == std::string::npos) continue;
        std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        key.erase(key.find_last_not_of(" \t") + 1);
        try
        {
            const float v = std::stof(value);
            if (key == "bottom") r.bottom = v;
            else if (key == "top") r.top = v;
            else if (key == "half_width") r.half_width = v;
        }
        catch (...) {} // a value that is not a number leaves the default
    }
    // Nonsense (upside down, or no width) is the whole slot rather than no picture.
    if (!(r.top > r.bottom) || !(r.half_width > 0)) r = FaceRect{};
    return r;
}

std::shared_ptr<const Mesh> load_model(const std::string& model, const std::string& medium)
{
    const fs::path folder = mesh_folder();
    const fs::path pack = object_detail() == "medium" ? fs::path() : sieve::cli::find_data_folder("packs") / sieve::from_u8(object_detail()) / "meshes";
    for (const fs::path& name : {fs::path(model + "-" + medium + ".obj"), fs::path("templates") / (model + ".obj")})
        for (const fs::path& from : {pack, folder})
            if (!from.empty())
                if (auto m = load_obj(from / name)) return m;
    return nullptr;
}

std::shared_ptr<const Mesh> facing_x(const Mesh& mesh)
{
    auto out = std::make_shared<Mesh>(mesh);
    out->tris.clear();
    for (const MeshTri& t : mesh.tris)
        if (t.n.x > 0.3f || t.n.y > 0.7f) out->tris.push_back(t);
    if (out->tris.empty()) out->tris = mesh.tris;
    return out;
}

// One side of a corridor mesh removed: every triangle that lies in the wall at `sign * x` goes,
// leaving the floor, the ceiling and the other wall. Used for the binary line, which is an
// ordinary tile of corridor with one side missing (world.hpp). The test is the whole triangle
// standing out at that side, so a floor or ceiling panel that merely reaches the wall is kept.
std::shared_ptr<const Mesh> half_x(const Mesh& mesh, float sign, float at)
{
    auto out = std::make_shared<Mesh>(mesh);
    out->tris.clear();
    for (const MeshTri& t : mesh.tris)
    {
        const bool in_wall = t.p[0].x * sign >= at && t.p[1].x * sign >= at && t.p[2].x * sign >= at;
        if (!in_wall) out->tris.push_back(t);
    }
    if (out->tris.empty()) out->tris = mesh.tris;
    fit_bounds(*out);
    return out;
}

// A box, as two triangles a face: the short wall on the binary line's open edge.
std::shared_ptr<const Mesh> box_mesh(Vec3 lo, Vec3 hi, SDL_FColor kd)
{
    auto out = std::make_shared<Mesh>();
    out->source = "(generated)";
    out->lo = lo;
    out->hi = hi;
    auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 n) {
        out->tris.push_back({{a, b, c}, n, kd});
        out->tris.push_back({{a, c, d}, n, kd});
    };
    const Vec3 l = lo, h = hi;
    quad({l.x, l.y, l.z}, {l.x, h.y, l.z}, {l.x, h.y, h.z}, {l.x, l.y, h.z}, {-1, 0, 0});
    quad({h.x, l.y, h.z}, {h.x, h.y, h.z}, {h.x, h.y, l.z}, {h.x, l.y, l.z}, {1, 0, 0});
    quad({l.x, h.y, l.z}, {h.x, h.y, l.z}, {h.x, h.y, h.z}, {l.x, h.y, h.z}, {0, 1, 0});
    quad({l.x, l.y, l.z}, {l.x, l.y, h.z}, {h.x, l.y, h.z}, {h.x, l.y, l.z}, {0, -1, 0});
    quad({l.x, l.y, l.z}, {h.x, l.y, l.z}, {h.x, h.y, l.z}, {l.x, h.y, l.z}, {0, 0, -1});
    quad({l.x, l.y, h.z}, {l.x, h.y, h.z}, {h.x, h.y, h.z}, {h.x, l.y, h.z}, {0, 0, 1});
    return out;
}

// A few worker threads, each drawing one band of the screen; the calling thread takes a band too.
struct MeshBatch::Pool
{
    explicit Pool(unsigned workers)
    {
        for (unsigned i = 0; i < workers; ++i) threads.emplace_back([this, i] { run(i + 1); });
    }
    ~Pool()
    {
        {
            std::lock_guard<std::mutex> lock(mu);
            stop = true;
        }
        wake.notify_all();
        for (auto& t : threads) t.join();
    }
    // Runs job(band) for bands 0 .. bands-1, band 0 on this thread; returns when all are done.
    void run_all(const std::function<void(unsigned)>& f)
    {
        {
            std::lock_guard<std::mutex> lock(mu);
            job = &f;
            ++generation;
            pending = unsigned(threads.size());
        }
        wake.notify_all();
        f(0);
        std::unique_lock<std::mutex> lock(mu);
        done.wait(lock, [this] { return pending == 0; });
        job = nullptr;
    }
    unsigned bands() const { return unsigned(threads.size()) + 1; }

private:
    void run(unsigned band)
    {
        uint64_t seen = 0;
        for (;;)
        {
            const std::function<void(unsigned)>* f = nullptr;
            {
                std::unique_lock<std::mutex> lock(mu);
                wake.wait(lock, [&] { return stop || generation != seen; });
                if (stop) return;
                seen = generation;
                f = job;
            }
            (*f)(band);
            std::lock_guard<std::mutex> lock(mu);
            if (--pending == 0) done.notify_one();
        }
    }
    std::vector<std::thread> threads;
    std::mutex mu;
    std::condition_variable wake, done;
    const std::function<void(unsigned)>* job = nullptr;
    uint64_t generation = 0;
    unsigned pending = 0;
    bool stop = false;
};

MeshBatch::MeshBatch()
{
    const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
    pool_ = std::make_unique<Pool>(std::min(hw, 8u) - 1);
}

MeshBatch::~MeshBatch() { release(); }

void MeshBatch::run_bands(const std::function<void(unsigned, unsigned)>& f)
{
    const unsigned bands = pool_->bands();
    pool_->run_all([&](unsigned b) { f(b, bands); });
}

void MeshBatch::release()
{
    if (texture_) gpu::destroy(texture_);
    texture_ = nullptr;
    texture_owner_ = nullptr;
    tex_w_ = tex_h_ = 0;
    tex_clear_ = false;
    last_ = {0, 0, 0, 0};
}

void MeshBatch::begin_ortho(float centre_x, float centre_y, float scale, int width, int height)
{
    cam_ = nullptr;
    ortho_ = true;
    overlay_ = true;
    ocx_ = centre_x, ocy_ = centre_y, oscale_ = std::max(1e-6f, scale);
    bg_ = {0, 0, 0, 1};
    bg_argb_ = 0;
    w_ = std::max(1, width);
    h_ = std::max(1, height);
    tris_.clear();
    edges_.clear();
    balls_.clear();
    panes_.clear();
}

Point2 MeshBatch::project(Vec3 c) const
{
    if (ortho_) return {ocx_ + c.x * oscale_, ocy_ - c.y * oscale_};
    return cam_->project_camera(c);
}

void MeshBatch::begin_overlay(const Camera& cam, int width, int height)
{
    begin(cam, SDL_Color{0, 0, 0, 255}, width, height);
    overlay_ = true;
    bg_argb_ = 0; // (clear where nothing is drawn)
}

void MeshBatch::begin(const Camera& cam, SDL_Color background, int width, int height)
{
    cam_ = &cam;
    overlay_ = false;
    ortho_ = false;
    edges_.clear();
    balls_.clear();
    panes_.clear();
    bg_ = {background.r / 255.0f, background.g / 255.0f, background.b / 255.0f, 1.0f};
    bg_argb_ = argb(background);
    w_ = std::max(1, width);
    h_ = std::max(1, height);
    tris_.clear();
}

void MeshBatch::push(const Vec3* c, uint32_t colour, float bias, const float (*uv)[2], const sieve::RgbaImage* picture, const Vec3* rgb, const Paint* paint)
{
    Tri t;
    t.colour = colour;
    t.picture = picture;
    float iz[3];
    for (int i = 0; i < 3; ++i)
    {
        const Point2 p = project(c[i]);
        t.x[i] = p.x;
        t.y[i] = p.y;
        iz[i] = ortho_ ? nearness(c[i].z) : (1.0f + bias) / c[i].z;
    }
    t.ymin = std::min({t.y[0], t.y[1], t.y[2]});
    t.ymax = std::max({t.y[0], t.y[1], t.y[2]});
    if (t.ymax < 0 || t.ymin > float(h_)) return;
    if (std::max({t.x[0], t.x[1], t.x[2]}) < 0 || std::min({t.x[0], t.x[1], t.x[2]}) > float(w_)) return;
    // The plane of 1/z, once per triangle (not once per band that draws it).
    const float det = (t.x[1] - t.x[0]) * (t.y[2] - t.y[0]) - (t.x[2] - t.x[0]) * (t.y[1] - t.y[0]);
    if (std::fabs(det) < 1e-6f) return; // edge-on: no area
    const float d1 = iz[1] - iz[0], d2 = iz[2] - iz[0];
    t.A = (d1 * (t.y[2] - t.y[0]) - d2 * (t.y[1] - t.y[0])) / det;
    t.B = (d2 * (t.x[1] - t.x[0]) - d1 * (t.x[2] - t.x[0])) / det;
    t.C = iz[0] - t.A * t.x[0] - t.B * t.y[0];
    if (paint)
    {
        uv = paint->uv;
        t.texture = paint->texture;
        for (int k = 0; k < 3; ++k) t.mul[k] = paint->mul[k], t.add[k] = paint->add[k];
        t.foot = paint->texels / (ortho_ ? oscale_ : cam_->focal());
    }
    if ((picture || paint) && uv)
    {
        // u/z and v/z are planar on the screen as 1/z is: the same plane fit for each.
        auto plane = [&](float q0, float q1, float q2, float& A, float& B, float& C) {
            const float e1 = q1 - q0, e2 = q2 - q0;
            A = (e1 * (t.y[2] - t.y[0]) - e2 * (t.y[1] - t.y[0])) / det;
            B = (e2 * (t.x[1] - t.x[0]) - e1 * (t.x[2] - t.x[0])) / det;
            C = q0 - A * t.x[0] - B * t.y[0];
        };
        plane(uv[0][0] * iz[0], uv[1][0] * iz[1], uv[2][0] * iz[2], t.Au, t.Bu, t.Cu);
        plane(uv[0][1] * iz[0], uv[1][1] * iz[1], uv[2][1] * iz[2], t.Av, t.Bv, t.Cv);
    }
    if (rgb)
    {
        // Each of red, green and blue a plane over the screen through the corners' (taken straight across
        // the screen, not with perspective: the faces it is used for are small, and a step in light across
        // a face of a few pixels does not show).
        t.shaded = true;
        const float e1x = t.x[1] - t.x[0], e1y = t.y[1] - t.y[0], e2x = t.x[2] - t.x[0], e2y = t.y[2] - t.y[0];
        for (int k = 0; k < 3; ++k)
        {
            const float q0 = k == 0 ? rgb[0].x : k == 1 ? rgb[0].y : rgb[0].z;
            const float q1 = k == 0 ? rgb[1].x : k == 1 ? rgb[1].y : rgb[1].z;
            const float q2 = k == 0 ? rgb[2].x : k == 1 ? rgb[2].y : rgb[2].z;
            const float f1 = q1 - q0, f2 = q2 - q0;
            t.Ac[k] = (f1 * e2y - f2 * e1y) / det;
            t.Bc[k] = (f2 * e1x - f1 * e2x) / det;
            t.Cc[k] = q0 - t.Ac[k] * t.x[0] - t.Bc[k] * t.y[0];
        }
    }
    tris_.push_back(t);
}

// A triangle in camera space, cut at the near plane (one or two triangles, or none: wholly behind
// the eye, no corner is kept and nothing is pushed). `bias` is pushed with each piece.
void MeshBatch::clip_push(const Vec3* in, uint32_t colour, float bias, const Vec3* rgb, const Paint* paint)
{
    const float nz = near_limit();
    if (in[0].z >= nz && in[1].z >= nz && in[2].z >= nz)
    {
        push(in, colour, bias, nullptr, nullptr, rgb, paint);
        return;
    }
    Vec3 out[4], out_rgb[4];
    float out_uv[4][2] = {};
    int m = 0;
    for (int i = 0; i < 3; ++i)
    {
        const Vec3 p = in[i], q = in[(i + 1) % 3];
        const int j = (i + 1) % 3;
        if (p.z >= nz)
        {
            if (rgb) out_rgb[m] = rgb[i];
            if (paint) out_uv[m][0] = paint->uv[i][0], out_uv[m][1] = paint->uv[i][1];
            out[m++] = p;
        }
        if ((p.z >= nz) != (q.z >= nz))
        {
            const float f = (nz - p.z) / (q.z - p.z);
            if (rgb) out_rgb[m] = rgb[i] + (rgb[j] - rgb[i]) * f;
            if (paint)
                for (int k = 0; k < 2; ++k) out_uv[m][k] = paint->uv[i][k] + (paint->uv[j][k] - paint->uv[i][k]) * f;
            out[m++] = p + (q - p) * f;
        }
    }
    for (int i = 1; i + 1 < m; ++i)
    {
        const Vec3 tri[3] = {out[0], out[i], out[i + 1]};
        const Vec3 tri_rgb[3] = {out_rgb[0], out_rgb[i], out_rgb[i + 1]};
        Paint cut;
        if (paint)
        {
            cut = *paint;
            const int at[3] = {0, i, i + 1};
            for (int k = 0; k < 3; ++k) cut.uv[k][0] = out_uv[at[k]][0], cut.uv[k][1] = out_uv[at[k]][1];
        }
        push(tri, colour, bias, nullptr, nullptr, rgb ? tri_rgb : nullptr, paint ? &cut : nullptr);
    }
}

void MeshBatch::add_face_shaded(const Vec3 world[3], const uint32_t argb[3])
{
    const Vec3 in[3] = {cam_->to_camera(world[0]), cam_->to_camera(world[1]), cam_->to_camera(world[2])};
    add_face_shaded_cam(in, argb);
}

void MeshBatch::add_face_shaded_cam(const Vec3 c[3], const uint32_t argb[3])
{
    Vec3 rgb[3];
    for (int i = 0; i < 3; ++i) rgb[i] = Vec3{float((argb[i] >> 16) & 0xFFu), float((argb[i] >> 8) & 0xFFu), float(argb[i] & 0xFFu)};
    clip_push(c, argb[0], 0, rgb);
}

void MeshBatch::add_face(const Vec3 world[3], uint32_t argb)
{
    const Vec3 in[3] = {cam_->to_camera(world[0]), cam_->to_camera(world[1]), cam_->to_camera(world[2])};
    add_face_cam(in, argb);
}

void MeshBatch::add_face_painted(const Vec3 world[3], const Texture& texture, const float uv[3][2], float texels, const float mul[3], const float add[3])
{
    const Vec3 in[3] = {cam_->to_camera(world[0]), cam_->to_camera(world[1]), cam_->to_camera(world[2])};
    Paint p{&texture, {}, {mul[0], mul[1], mul[2]}, {add[0] * 255, add[1] * 255, add[2] * 255}, texels};
    std::copy(&uv[0][0], &uv[0][0] + 6, &p.uv[0][0]);
    clip_push(in, texture.mean, 0, nullptr, &p);
}

void MeshBatch::add_picture(const Vec3 world[4], const sieve::RgbaImage& picture)
{
    if (picture.width == 0 || picture.height == 0) return;
    Vec3 c[4];
    for (int i = 0; i < 4; ++i)
    {
        c[i] = cam_->to_camera(world[i]);
        if (c[i].z < cam_->near_z) return;
    }
    const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const Vec3 t1[3] = {c[0], c[1], c[2]}, t2[3] = {c[0], c[2], c[3]};
    const float uv1[3][2] = {{uv[0][0], uv[0][1]}, {uv[1][0], uv[1][1]}, {uv[2][0], uv[2][1]}};
    const float uv2[3][2] = {{uv[0][0], uv[0][1]}, {uv[2][0], uv[2][1]}, {uv[3][0], uv[3][1]}};
    push(t1, 0xFF000000u, 0, uv1, &picture);
    push(t2, 0xFF000000u, 0, uv2, &picture);
}

void MeshBatch::add_edge(Vec3 a, Vec3 b, uint32_t argb) { add_edge_cam(cam_->to_camera(a), cam_->to_camera(b), argb); }

void MeshBatch::add_edge_cam(Vec3 ca, Vec3 cb, uint32_t argb)
{
    const float nz = near_limit();
    if (ca.z < nz && cb.z < nz) return;
    if (ca.z < nz) ca = ca + (cb - ca) * ((nz - ca.z) / (cb.z - ca.z));
    else if (cb.z < nz) cb = cb + (ca - cb) * ((nz - cb.z) / (ca.z - cb.z));
    const Point2 pa = project(ca), pb = project(cb);
    edges_.push_back({pa.x, pa.y, pb.x, pb.y, nearness(ca.z), nearness(cb.z), argb});
}

void MeshBatch::add_face_cam(const Vec3 c[3], uint32_t argb) { clip_push(c, argb, 0); }

void MeshBatch::add_sphere(Vec3 world_centre, float radius, const SphereLook& look) { add_sphere_cam(cam_->to_camera(world_centre), radius, look); }

void MeshBatch::add_sphere_cam(Vec3 c, float radius, const SphereLook& look)
{
    if (radius <= 0) return;
    if (!ortho_ && c.z - radius < cam_->near_z) return; // (reaching behind the eye: not drawn)
    const Point2 p = project(c);
    // Camera units a pixel at its centre's depth (square-on: everywhere the same).
    const float k = ortho_ ? 1.0f / oscale_ : c.z / cam_->focal();
    const float rs = std::max(radius / k, look.min_radius);
    if (p.x + rs < 0 || p.x - rs > float(w_) || p.y + rs < 0 || p.y - rs > float(h_)) return;
    balls_.push_back({p.x, p.y, rs, c.z, radius, k, look});
}
void MeshBatch::add(const Mesh& mesh, const Placement& at)
{
    const Camera& cam = *cam_;
    auto place = [&](Vec3 p) {
        p = p * at.scale;
        p.y *= at.scale_y;
        if (at.mirror_x) p.x = -p.x;
        return p + at.offset;
    };
    Vec3 in[3];
    for (const MeshTri& t : mesh.tris)
    {
        const Vec3 a = place(t.p[0]), b = place(t.p[1]), c = place(t.p[2]);
        Vec3 n = t.n;
        if (at.mirror_x) n.x = -n.x;
        if (at.scale_y != 1.0f) n = normalize(Vec3{n.x * at.scale_y, n.y, n.z * at.scale_y}); // normals scale inversely
        // Faces turned away from the camera cannot be seen.
        const Vec3 centre = (a + b + c) * (1.0f / 3.0f);
        const Vec3 to_eye = cam.pos - centre;
        if (dot(n, to_eye) <= 0) continue;
        in[0] = cam.to_camera(a);
        in[1] = cam.to_camera(b);
        in[2] = cam.to_camera(c);
        const float nz = cam.near_z;
        if (in[0].z < nz && in[1].z < nz && in[2].z < nz) continue;
        // Shading: a light from the eye, plus some ambient; then fog into the background.
        const float dist = std::sqrt(dot(to_eye, to_eye));
        // Lit along the view direction rather than towards each face's centre, so the two halves of
        // a flat quad come out exactly the same shade.
        const float lambert = std::clamp(-dot(n, cam.forward()), 0.0f, 1.0f);
        const float shade = 0.35f + 0.65f * lambert;
        const float fog = std::clamp(std::max((dist - 10.0f) / 45.0f, at.dim), 0.0f, 1.0f);
        auto channel = [&](float k, float bg) { return uint32_t(std::clamp(k * shade * (1 - fog) + bg * fog, 0.0f, 1.0f) * 255.0f + 0.5f); };
        const uint32_t colour = 0xFF000000u | channel(t.kd.r, bg_.r) << 16 | channel(t.kd.g, bg_.g) << 8 | channel(t.kd.b, bg_.b);
        // (add runs only with perspective, where clip_push's near limit is this camera's near_z.)
        if (t.texture >= 0)
        {
            Paint paint{mesh.textures[size_t(t.texture)].get(), {}, {shade * (1 - fog), shade * (1 - fog), shade * (1 - fog)}, {bg_.r * fog * 255, bg_.g * fog * 255, bg_.b * fog * 255}, t.texels / at.scale};
            std::copy(&t.uv[0][0], &t.uv[0][0] + 6, &paint.uv[0][0]);
            clip_push(in, colour, at.depth_bias, nullptr, &paint);
            continue;
        }
        clip_push(in, colour, at.depth_bias);
    }
}

bool MeshBatch::add_as_pane(const Mesh& mesh, const Placement& at)
{
    Standing s;
    const float across = at.mirror_x ? -at.scale : at.scale;
    s.origin = at.offset;
    s.x = {across, 0, 0}, s.y = {0, at.scale * at.scale_y, 0}, s.z = {0, 0, at.scale};
    // Lit and faded as add does, its distance taken once, at its middle.
    PaneSet& panes = panes_of(mesh);
    const Vec3 c = panes.middle(), to = cam_->pos - (s.origin + s.x * c.x + s.y * c.y + s.z * c.z);
    s.light = cam_->forward() * -1.0f;
    s.fog = std::clamp(std::max((std::sqrt(dot(to, to)) - 10.0f) / 45.0f, at.dim), 0.0f, 1.0f);
    s.haze = bg_;
    return add_pane(panes, s);
}

bool MeshBatch::add_pane(PaneSet& panes, const Standing& at)
{
    if (ortho_) return false;
    const Camera& cam = *cam_;
    const Vec3 c = panes.middle();
    const Vec3 centre = at.origin + at.x * c.x + at.y * c.y + at.z * c.z;
    // The world to the model's own axes: rows of the inverse of (x y z).
    const float det = dot(at.x, cross(at.y, at.z));
    if (std::fabs(det) < 1e-20f) return false;
    const Vec3 ix = cross(at.y, at.z) * (1 / det), iy = cross(at.z, at.x) * (1 / det), iz = cross(at.x, at.y) * (1 / det);
    auto own = [&](Vec3 w) { return Vec3{dot(ix, w), dot(iy, w), dot(iz, w)}; };
    const Vec3 eye = own(cam.pos - centre);
    const float r = panes.radius();
    if (dot(eye, eye) <= r * r * 1.1f) return false; // (within it: the owner draws the model)
    const Pane& p = panes.towards(eye);
    const float reach = std::sqrt(std::max({dot(at.x, at.x), dot(at.y, at.y), dot(at.z, at.z)})) * r;
    const Vec3 cc = cam.to_camera(centre);
    if (cc.z + reach < cam.near_z) return true; // (all of it behind the eye: nothing to draw)
    if (cc.z - reach < cam.near_z) return false;
    if (p.lo[0] > p.hi[0]) return false; // (nothing seen from there: a model of faces edge-on)
    // On the screen it is within the corners of the box its pane fills (all in front of the eye, as its
    // ball is).
    float sx0 = 1e30f, sx1 = -1e30f, sy0 = 1e30f, sy1 = -1e30f;
    for (int i = 0; i < 8; ++i)
    {
        Vec3 v{};
        for (const auto& [axis, at_] : {std::pair{&p.right, i & 1 ? p.hi[0] : p.lo[0]}, {&p.up, i & 2 ? p.hi[1] : p.lo[1]}, {&p.eye, i & 4 ? p.hi[2] : p.lo[2]}})
            v = v + Vec3{(*axis)[0], (*axis)[1], (*axis)[2]} * (at_ * r / 0.97f);
        const Vec3 at_eye = cam.to_camera(centre + at.x * v.x + at.y * v.y + at.z * v.z);
        if (at_eye.z < cam.near_z) return false;
        const Point2 s = cam.project_camera(at_eye);
        sx0 = std::min(sx0, s.x), sx1 = std::max(sx1, s.x), sy0 = std::min(sy0, s.y), sy1 = std::max(sy1, s.y);
    }
    if (sx1 < 0 || sy1 < 0 || sx0 > float(w_) || sy0 > float(h_)) return true;
    PaneQuad q;
    q.pane = &p;
    q.away = cc.z;
    q.x0 = int(std::floor(std::max(0.0f, sx0))), q.x1 = int(std::min(float(w_ - 1), std::ceil(sx1)));
    q.y0 = int(std::floor(std::max(0.0f, sy0))), q.y1 = int(std::min(float(h_ - 1), std::ceil(sy1)));
    if (q.x0 > q.x1 || q.y0 > q.y1) return true;
    // A pixel's ray in the pane's frame, the pane's square running -1 to 1 (the model's radius 0.97).
    const float k = 0.97f / r;
    auto framed = [&](Vec3 v) {
        auto d = [&](const std::array<float, 3>& a) { return (a[0] * v.x + a[1] * v.y + a[2] * v.z) * k; };
        return Vec3{d(p.right), d(p.up), d(p.eye)};
    };
    // (to_camera's rows give the camera's own axes in the world)
    const Vec3 zero = cam.to_camera(cam.pos + Vec3{1, 0, 0}), one = cam.to_camera(cam.pos + Vec3{0, 1, 0}), two = cam.to_camera(cam.pos + Vec3{0, 0, 1});
    const Vec3 right{zero.x, one.x, two.x}, up{zero.y, one.y, two.y}, ahead{zero.z, one.z, two.z};
    q.from = framed(eye);
    q.dx = framed(own(right * (1 / cam.focal()))), q.dy = framed(own(up * (-1 / cam.focal())));
    const Point2 mid = cam.centre();
    q.d0 = framed(own(ahead)) - q.dx * mid.x - q.dy * mid.y;
    // A normal goes by the inverse, turned over: n.x * ix + n.y * iy + n.z * iz.
    q.nx = ix, q.ny = iy, q.nz = iz;
    q.light = at.light;
    q.ambient = at.ambient, q.strength = at.strength;
    const float clear = 1 - at.fog, tint[3] = {at.tint.r, at.tint.g, at.tint.b}, haze[3] = {at.haze.r, at.haze.g, at.haze.b};
    for (int j = 0; j < 3; ++j) q.tint[j] = tint[j] * clear, q.haze[j] = haze[j] * at.fog * 255;
    panes_.push_back(q);
    return true;
}

// The panes in rows y0 .. y1-1. Each pixel's ray is followed through the box the pane fills from its near
// side to its far side, a step for every cell it passes over (24 at most), until it is behind the surface the pane holds there; then the
// crossing is halved down to. That is where the model itself would be met, but for what the pane's own
// angle did not see, so the depth, and what hides what, is the model's.
void MeshBatch::raster_panes(int y0, int y1)
{
    constexpr int kMostSteps = 24, kHalvings = 5;
    constexpr float N = float(kPaneSide);
    for (const PaneQuad& q : panes_)
    {
        const PaneCell* cells = q.pane->cells.data();
        for (int y = std::max(y0, q.y0); y <= std::min(y1 - 1, q.y1); ++y)
        {
            uint32_t* cp = pixels_ + size_t(y - oy_) * size_t(pitch_);
            float* dp = depth_.data() + size_t(y - oy_) * size_t(rw_);
            for (int x = q.x0; x <= q.x1; ++x)
            {
                const Vec3 d = q.dx * (float(x) + 0.5f) + q.dy * (float(y) + 0.5f) + q.d0;
                if (d.z >= -1e-6f) continue;
                // Where it is between the box's near and far faces, and within its sides (t: camera depth).
                const Pane& p = *q.pane;
                float t0 = (p.hi[2] - q.from.z) / d.z, t1 = (p.lo[2] - q.from.z) / d.z;
                auto within = [&](float o, float v, float lo, float hi) {
                    if (std::fabs(v) < 1e-9f)
                    {
                        if (o < lo || o > hi) t1 = -1;
                        return;
                    }
                    const float a = (lo - o) / v, b = (hi - o) / v;
                    t0 = std::max(t0, std::min(a, b)), t1 = std::min(t1, std::max(a, b));
                };
                within(q.from.x, d.x, p.lo[0], p.hi[0]), within(q.from.y, d.y, p.lo[1], p.hi[1]);
                if (t0 >= t1 || t0 <= 0 || 1 / t0 <= dp[x - ox_]) continue; // (missed it, or hidden)
                auto cell = [&](float t) -> const PaneCell& {
                    const int u = std::clamp(int((q.from.x + d.x * t + 1) * 0.5f * N), 0, int(kPaneSide) - 1), v = std::clamp(int((1 - q.from.y - d.y * t) * 0.5f * N), 0, int(kPaneSide) - 1);
                    return cells[size_t(v) * kPaneSide + size_t(u)];
                };
                const int steps = std::min(kMostSteps, 1 + int((std::fabs(d.x) + std::fabs(d.y)) * (t1 - t0) * 0.5f * N));
                const float step = (t1 - t0) / float(steps);
                float a = t0, b = t0;
                bool met = false;
                for (int i = 0; i <= steps && !met; ++i)
                {
                    a = b, b = t0 + step * float(i);
                    met = cell(b).lift >= q.from.z + d.z * b;
                }
                if (!met) continue;
                for (int i = 0; i < kHalvings; ++i)
                {
                    const float m = (a + b) * 0.5f;
                    (cell(m).lift >= q.from.z + d.z * m ? b : a) = m;
                }
                const PaneCell& c = cell(b);
                const float iz = 1 / b;
                if (iz <= dp[x - ox_]) continue;
                dp[x - ox_] = iz;
                const Vec3 n = normalize(q.nx * c.n[0] + q.ny * c.n[1] + q.nz * c.n[2]);
                const float light = q.ambient + q.strength * std::clamp(dot(n, q.light), 0.0f, 1.0f);
                uint32_t px = 0xFF000000u;
                for (int j = 0; j < 3; ++j)
                    px |= uint32_t(std::clamp(float(c.rgb >> (16 - 8 * j) & 255) * light * q.tint[j] + q.haze[j], 0.0f, 255.0f) + 0.5f) << (16 - 8 * j);
                cp[x - ox_] = px;
            }
        }
    }
}

// Rows y0 .. y1-1: clear them, then fill every triangle that reaches them. A pixel is covered
// when its centre is inside the triangle (so neighbouring triangles never both draw an edge
// pixel, and leave no gaps); 1/z is planar in screen space, so it is interpolated exactly.
void MeshBatch::raster_band(int y0, int y1)
{
    // (rows and columns of the rectangle drawn: x from ox_ to xe - 1, its pixel at x - ox_ in its row)
    const int W = rw_, P = pitch_, ox = ox_, xe = ox_ + rw_;
    std::fill(pixels_ + std::ptrdiff_t(y0 - oy_) * P, pixels_ + std::ptrdiff_t(y1 - oy_) * P, bg_argb_);
    std::fill(depth_.begin() + std::ptrdiff_t(y0 - oy_) * W, depth_.begin() + std::ptrdiff_t(y1 - oy_) * W, 0.0f);
    for (const Tri& t : tris_)
    {
        if (t.ymax < float(y0) || t.ymin > float(y1)) continue;
        const float A = t.A, B = t.B, C = t.C;
        const int ya = std::max(y0, int(std::ceil(t.ymin - 0.5f))), yb = std::min(y1 - 1, int(std::ceil(t.ymax - 0.5f)) - 1);
        for (int y = ya; y <= yb; ++y)
        {
            const float yc = float(y) + 0.5f;
            // Where the row crosses the triangle's edges.
            float xl = 1e30f, xr = -1e30f;
            for (int e = 0; e < 3; ++e)
            {
                float ax = t.x[e], ay = t.y[e], bx = t.x[(e + 1) % 3], by = t.y[(e + 1) % 3];
                if ((ay <= yc) == (by <= yc)) continue; // this edge does not cross the row
                // The same edge is shared by the neighbouring triangle, walked the other way:
                // order its ends so both compute the very same crossing (no cracks).
                if (ay > by || (ay == by && ax > bx))
                {
                    std::swap(ax, bx);
                    std::swap(ay, by);
                }
                const float x = ax + (bx - ax) * (yc - ay) / (by - ay);
                xl = std::min(xl, x);
                xr = std::max(xr, x);
            }
            if (xl > xr) continue;
            const int xa = std::max(ox, int(std::ceil(xl - 0.5f))), xb = std::min(xe - 1, int(std::ceil(xr - 0.5f)) - 1);
            if (xa > xb) continue;
            const float row = B * yc + C + A * 0.5f;
            uint32_t* cp = pixels_ + size_t(y - oy_) * size_t(P);
            float* dp = depth_.data() + size_t(y - oy_) * size_t(W);
            for (int x = xa; x <= xb; ++x)
            {
                const float iz = A * float(x) + row; // evaluated, not accumulated: no drift on long spans
                if (iz > dp[x - ox])
                {
                    dp[x - ox] = iz;
                    if (t.picture)
                    {
                        // (the picture's pixel there: u/z and v/z over 1/z, nearest)
                        const float xc = float(x) + 0.5f;
                        const float u = (t.Au * xc + t.Bu * yc + t.Cu) / iz, v = (t.Av * xc + t.Bv * yc + t.Cv) / iz;
                        const sieve::RgbaImage& img = *t.picture;
                        const uint32_t tx = std::min(img.width - 1, uint32_t(std::max(0.0f, u) * float(img.width)));
                        const uint32_t ty = std::min(img.height - 1, uint32_t(std::max(0.0f, v) * float(img.height)));
                        const uint8_t* q = img.rgba.data() + (size_t(ty) * img.width + tx) * 4;
                        cp[x - ox] = 0xFF000000u | uint32_t(q[0]) << 16 | uint32_t(q[1]) << 8 | q[2];
                    }
                    else if (t.texture)
                    {
                        const float xc = float(x) + 0.5f;
                        const uint32_t c = t.texture->at((t.Au * xc + t.Bu * yc + t.Cu) / iz, (t.Av * xc + t.Bv * yc + t.Cv) / iz, ortho_ ? t.foot : t.foot / iz);
                        uint32_t px = 0xFF000000u;
                        for (int k = 0; k < 3; ++k)
                            px |= uint32_t(std::min(255.0f, float(c >> (16 - 8 * k) & 255) * t.mul[k] + t.add[k]) + 0.5f) << (16 - 8 * k);
                        cp[x - ox] = px;
                    }
                    else if (t.shaded)
                    {
                        // (each of red, green and blue from its plane, held to 0..255)
                        const float xc = float(x) + 0.5f;
                        uint32_t px = 0xFF000000u;
                        for (int k = 0; k < 3; ++k)
                            px |= uint32_t(std::clamp(t.Ac[k] * xc + t.Bc[k] * yc + t.Cc[k], 0.0f, 255.0f) + 0.5f) << (16 - 8 * k);
                        cp[x - ox] = px;
                    }
                    else cp[x - ox] = t.colour;
                }
            }
        }
    }
    raster_panes(y0, y1);
    raster_balls(y0, y1);
    // The edges, over the faces, each pixel where nothing nearer is (with a little leeway, so a face's
    // own edge shows on it).
    for (const Edge& e : edges_)
    {
        if (std::max(e.y0, e.y1) < float(y0) || std::min(e.y0, e.y1) >= float(y1)) continue;
        const int steps = std::max(1, int(std::ceil(std::max(std::fabs(e.x1 - e.x0), std::fabs(e.y1 - e.y0)))));
        // Only the steps that can land in this band's rows (OPTIMISATIONS 5): a step moves the point at
        // most a pixel, so the steps where the line is within a row of the band, and one more either
        // side, hold every point in it. Each is worked out and tested as before, so the pixels are the
        // same; the band's other steps were each thrown away by that test.
        int s_lo = 0, s_hi = steps;
        if (const float dy = e.y1 - e.y0; dy != 0)
        {
            const double a = (double(y0) - 1.0 - double(e.y0)) / double(dy) * steps, b = (double(y1) + 1.0 - double(e.y0)) / double(dy) * steps;
            s_lo = int(std::clamp(std::floor(std::min(a, b)) - 1.0, 0.0, double(steps)));
            s_hi = int(std::clamp(std::ceil(std::max(a, b)) + 1.0, 0.0, double(steps)));
        }
        for (int s = s_lo; s <= s_hi; ++s)
        {
            const float u = float(s) / float(steps);
            const int x = int(e.x0 + (e.x1 - e.x0) * u), y = int(e.y0 + (e.y1 - e.y0) * u);
            if (x < ox || x >= xe || y < y0 || y >= y1) continue;
            const float n = e.n0 + (e.n1 - e.n0) * u;
            float& d = depth_[size_t(y - oy_) * size_t(W) + size_t(x - ox)];
            // (the leeway: half a percent of the nearness with perspective; two pixels' depth square-on)
            if (n < (ortho_ ? d - 2.0f / oscale_ : d * 0.995f)) continue;
            pixels_[size_t(y - oy_) * size_t(P) + size_t(x - ox)] = e.colour;
        }
    }
}

// The spheres in rows y0 .. y1-1: each pixel of its disc given the depth of its surface there (its
// centre's depth less the height of the sphere above that point), so where two spheres meet, or a sphere
// meets a face, the nearer surface wins pixel by pixel.
void MeshBatch::raster_balls(int y0, int y1)
{
    const int W = rw_, P = pitch_, ox = ox_;
    using Style = SphereLook::Style;
    for (const Ball& b : balls_)
    {
        const SphereLook& L = b.look;
        const float rs = b.rs;
        const int ya = std::max(y0, int(std::floor(b.sy - rs - 1))), yb = std::min(y1 - 1, int(std::ceil(b.sy + rs + 1)));
        const int xa = std::max(ox, int(std::floor(b.sx - rs - 1))), xb = std::min(ox + W - 1, int(std::ceil(b.sx + rs + 1)));
        const uint32_t base = L.argb;
        const float br = float((base >> 16) & 255), bg = float((base >> 8) & 255), bb = float(base & 255);
        auto scaled = [&](float light) {
            auto c = [&](float v) { return uint32_t(std::clamp(v * light, 0.0f, 255.0f) + 0.5f); };
            return 0xFF000000u | c(br) << 16 | c(bg) << 8 | c(bb);
        };
        // The depth of its surface at a point (dx, dy) pixels from its centre on the screen.
        auto near_at = [&](float dx, float dy) {
            const float d = std::sqrt(dx * dx + dy * dy) * b.k;
            const float lift = b.r * b.r > d * d ? std::sqrt(b.r * b.r - d * d) : 0.0f;
            return nearness(b.zc - lift);
        };
        for (int y = ya; y <= yb; ++y)
        {
            const float yc = float(y) + 0.5f;
            uint32_t* cp = pixels_ + size_t(y - oy_) * size_t(P);
            float* dp = depth_.data() + size_t(y - oy_) * size_t(W);
            for (int x = xa; x <= xb; ++x)
            {
                const float xc = float(x) + 0.5f, dx = xc - b.sx, dy = yc - b.sy, d2 = dx * dx + dy * dy;
                float n;
                uint32_t colour;
                if (L.style == Style::Ring)
                {
                    // (a ring a pixel and a half wide, at the depth of the sphere's outline)
                    const float d = std::sqrt(d2);
                    if (std::fabs(d - rs) > 0.75f) continue;
                    n = nearness(b.zc);
                    colour = base;
                }
                else if (L.style == Style::Voxels)
                {
                    // (this pixel's cell, in the disc where its centre is; its edge darker)
                    const float cell = std::max(1.0f, L.cell);
                    const float gx = std::floor((xc - L.grid_x) / cell), gy = std::floor((yc - L.grid_y) / cell);
                    const float qx = L.grid_x + (gx + 0.5f) * cell, qy = L.grid_y + (gy + 0.5f) * cell;
                    const float ex = qx - b.sx, ey = qy - b.sy;
                    if (ex * ex + ey * ey > rs * rs) continue;
                    n = near_at(ex, ey);
                    const float lx = xc - L.grid_x - gx * cell, ly = yc - L.grid_y - gy * cell;
                    const bool edge = lx < 1.0f || ly < 1.0f || lx > cell - 1.0f || ly > cell - 1.0f;
                    colour = edge ? scaled(0.55f) : base;
                }
                else
                {
                    if (d2 > rs * rs) continue;
                    n = near_at(dx, dy);
                    if (L.style == Style::Shaded)
                    {
                        // Lit from the upper left, towards the eye (Lambert's cosine over some ambient light).
                        const float nx = dx / rs, ny = dy / rs, nzz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                        const float lambert = std::max(0.0f, nx * -0.45f + ny * -0.55f + nzz * 0.70f);
                        colour = scaled(L.ambient + (1.0f - L.ambient) * lambert);
                    }
                    else colour = base;
                }
                if (n > dp[x - ox])
                {
                    dp[x - ox] = n;
                    cp[x - ox] = colour;
                }
            }
        }
    }
}

void MeshBatch::draw(SDL_Renderer* r)
{
    // The rectangle drawn. Square-on (the Character Creator's and the setup menu's characters, laid over
    // what is there), only the part of the target that what was added reaches: everywhere else the
    // picture was clear, and is left so. A character in a box drew all 1920 x 1080 pixels; drawn so, a
    // 20-sphere scene takes 2.6 ms a frame against 3.7 (OPTIMISATIONS 3). With perspective, the whole
    // target, as before.
    ox_ = 0, oy_ = 0, rw_ = w_, rh_ = h_;
    if (ortho_ && overlay_)
    {
        float lx = 1e30f, ly = 1e30f, hx = -1e30f, hy = -1e30f;
        auto reach = [&](float x0, float y0, float x1, float y1) {
            lx = std::min(lx, x0), ly = std::min(ly, y0), hx = std::max(hx, x1), hy = std::max(hy, y1);
        };
        for (const Tri& t : tris_) reach(std::min({t.x[0], t.x[1], t.x[2]}), t.ymin, std::max({t.x[0], t.x[1], t.x[2]}), t.ymax);
        for (const Edge& e : edges_) reach(std::min(e.x0, e.x1), std::min(e.y0, e.y1), std::max(e.x0, e.x1), std::max(e.y0, e.y1));
        for (const Ball& b : balls_) reach(b.sx - b.rs - 1, b.sy - b.rs - 1, b.sx + b.rs + 1, b.sy + b.rs + 1);
        // (two pixels of margin past what any of them can write: a face's pixels lie within its corners,
        // an edge's within its ends, a sphere's within a pixel of its disc)
        auto clamped = [](float v, int hi) { return int(std::clamp(v, 0.0f, float(hi))); };
        ox_ = clamped(std::floor(lx) - 2, w_), oy_ = clamped(std::floor(ly) - 2, h_);
        rw_ = clamped(std::ceil(hx) + 3, w_) - ox_, rh_ = clamped(std::ceil(hy) + 3, h_) - oy_;
        if (rw_ <= 0 || rh_ <= 0)
        {
            drawn_ = tris_.size(); // (nothing reaches the target: nothing to draw)
            return;
        }
    }
    const size_t n = size_t(rw_) * size_t(rh_);
    if (depth_.size() != n) depth_.assign(n, 0.0f);
    if (texture_ && (texture_owner_ != r || tex_w_ != w_ || tex_h_ != h_)) release();
    if (!texture_)
    {
        texture_ = gpu::create(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w_, h_);
        if (!texture_) return;
        SDL_SetTextureScaleMode(texture_, SDL_SCALEMODE_NEAREST);
        texture_owner_ = r;
        tex_w_ = w_;
        tex_h_ = h_;
    }
    // Into our own image, then one upload: writing into the texture's memory (SDL_LockTexture)
    // measured several times slower with the software renderer, which is the slowest case anyway.
    if (colour_.size() != n) colour_.assign(n, 0);
    pixels_ = colour_.data();
    pitch_ = rw_;
    // Bands of rows, one per thread.
    // (panes nearest first: what they hide is then passed over before its ray is followed)
    std::sort(panes_.begin(), panes_.end(), [](const PaneQuad& a, const PaneQuad& b) { return a.away < b.away; });
    const unsigned bands = pool_->bands();
    pool_->run_all([&](unsigned b) {
        const int y0 = oy_ + int(int64_t(rh_) * b / bands), y1 = oy_ + int(int64_t(rh_) * (b + 1) / bands);
        if (y1 > y0) raster_band(y0, y1);
    });
    drawn_ = tris_.size();
    panes_drawn_ = panes_.size();
    pixels_ = nullptr;
    SDL_SetTextureBlendMode(texture_, overlay_ ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE); // (laid over what is there, or the whole screen)
    if (rw_ == w_ && rh_ == h_)
    {
        SDL_UpdateTexture(texture_, nullptr, colour_.data(), w_ * 4);
        last_ = {0, 0, w_, h_};
    }
    else
    {
        // (the texture stays the target's size, so it is not made again as the rectangle changes; only
        // the rectangle is uploaded, after clearing what of the last one lies outside it)
        auto clear = [&](const SDL_Rect& c) {
            if (c.w <= 0 || c.h <= 0) return;
            if (zeros_.size() < size_t(c.w) * size_t(c.h)) zeros_.assign(size_t(c.w) * size_t(c.h), 0u);
            SDL_UpdateTexture(texture_, &c, zeros_.data(), c.w * 4);
        };
        const SDL_Rect at{ox_, oy_, rw_, rh_};
        if (!tex_clear_) clear({0, 0, w_, h_});
        else if (last_.x < at.x || last_.y < at.y || last_.x + last_.w > at.x + at.w || last_.y + last_.h > at.y + at.h) clear(last_);
        tex_clear_ = true;
        SDL_UpdateTexture(texture_, &at, colour_.data(), rw_ * 4);
        last_ = at;
    }
    SDL_RenderTexture(r, texture_, nullptr, nullptr);
}

} // namespace hallway
