// Sieve hallway — the models that replace the wireframe when Wireframe is off.
//
// Four models, one set per line (see data/meshes/templates/README.md):
//   hallway    one 8 m tile of corridor, doors included
//   bookshelf  the left wall's bookcase (the right wall's is its mirror image)
//   book       one slot's book, spine towards the corridor, 0.40 m tall
//   marker     the checkered start/finish strip on the floor
// For line M the file is <model>-<M>.obj in the meshes folder (data/meshes while developing,
// meshes/ next to the executable); if it is missing, templates/<model>.obj; if that is missing
// too, that part stays wireframe. Only what Wavefront .obj/.mtl files need for flat colour is
// read: v, vt, vn, f (any polygon, split into a fan), mtllib, usemtl, newmtl, Kd and map_Kd (a texture:
// a picture beside the .mtl, repeated past its edges), the last from a file on disk alone.
//
// Drawing: see MeshBatch, a small depth-buffered rasteriser (SDL's renderer keeps no depth).
#pragma once

#include "camera.hpp"
#include "object_look.hpp" // how a mesh is drawn: as itself, as panes, as voxels
#include "sieve/image.hpp" // RgbaImage: a picture on a face

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <istream>
#include <memory>
#include <string>
#include <vector>

namespace hallway {

struct MeshTri
{
    Vec3 p[3];
    Vec3 n;         // unit normal, from the face's winding or its vertex normals
    SDL_FColor kd;  // its material's colour
    int texture = -1;                               // Mesh::textures' index, or -1: kd alone
    float uv[3][2] = {{0, 0}, {0, 0}, {0, 0}};      // each corner's place on it, v up
    float texels = 0;                               // how many of its pixels a metre of the face takes
};

// A picture painted on faces, and smaller copies of it, each half the last, so that far off a pixel takes
// the mean of what it covers rather than one point of it.
struct Texture
{
    struct Level
    {
        uint32_t width = 0, height = 0;
        std::vector<uint32_t> argb;
    };
    std::vector<Level> levels;
    uint32_t mean = 0xFF808080u;
    explicit Texture(const sieve::RgbaImage& picture);
    // Its colour at (u, v), v up, both repeating; `foot` is how many of its pixels wide the asker is.
    uint32_t at(float u, float v, float foot) const
    {
        size_t l = 0;
        while (foot > 1.5f && l + 1 < levels.size()) foot *= 0.5f, ++l;
        const Level& L = levels[l];
        u -= std::floor(u), v -= std::floor(v);
        const uint32_t x = std::min(L.width - 1, uint32_t(u * float(L.width))), y = std::min(L.height - 1, uint32_t((1 - v) * float(L.height)));
        return L.argb[size_t(y) * L.width + x];
    }
};

struct Mesh
{
    std::vector<MeshTri> tris;
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; // bounds
    std::string source;                                  // the file it came from
    std::vector<std::shared_ptr<const Texture>> textures;
    mutable MeshLooks looks;                             // its panes and voxels, once drawn (object_look.hpp)
};

// Loads an .obj (and the .mtl it names). Returns null if the file cannot be read or has no faces.
std::shared_ptr<const Mesh> load_obj(const std::filesystem::path& path);
// The same from text already in memory (a member of a .sieve, say): `mtl_text` gives the text of a
// material library it names, empty if there is none. `source` is what the mesh says it came from.
std::shared_ptr<const Mesh> read_obj(std::istream& in, const std::string& source, const std::function<std::string(const std::string&)>& mtl_text);
// The same, reading no further once the mesh has more than `max_tris` triangles: what was read is
// returned, more than `max_tris` of them, for the caller to refuse as it would the whole file.
std::shared_ptr<const Mesh> read_obj(std::istream& in, const std::string& source, const std::function<std::string(const std::string&)>& mtl_text,
                                     size_t max_tris);

// The model for a line: <model>-<medium>.obj, else the template, else null (stays wireframe). At a
// detail other than medium, a pack's own of either name comes before the meshes folder's of that name.
std::shared_ptr<const Mesh> load_model(const std::string& model, const std::string& medium);

// Where the pre-rendered picture goes on a line's item, in the item model's own metres: the front
// faces the corridor at x = 0, y is up from the shelf board, and the picture is centred across the
// slot, half_width either side. Read from faces.ini beside the meshes, one section per medium;
// anything missing is the whole 0.28 x 0.40 m slot.
struct FaceRect
{
    float bottom = 0.0f, top = 0.40f, half_width = 0.14f;
    float aspect() const { return (top - bottom) / (2.0f * half_width); } // height over width
};
FaceRect load_face_rect(const std::string& medium);

// A cheap stand-in for a distant copy: only the faces turned towards +X (a book's spine, the
// side you see from the corridor, for the left wall) and up (its top).
std::shared_ptr<const Mesh> facing_x(const Mesh& mesh);

// A corridor mesh with one side removed, for the binary line's one-sided tile: `sign` is which
// side goes, `at` how far out a triangle must stand to count as being in that wall.
std::shared_ptr<const Mesh> half_x(const Mesh& mesh, float sign, float at);

// A solid box (the short wall on the binary line's open edge).
std::shared_ptr<const Mesh> box_mesh(Vec3 lo, Vec3 hi, SDL_FColor kd);

// Sets a mesh's bounds afresh from its triangles' corners, for a mesh read, cut down or moved.
// Minimum and maximum do not depend on the order the corners come in, so this gives exactly what
// growing the bounds triangle by triangle would.
void fit_bounds(Mesh& mesh);
std::filesystem::path mesh_folder();

// Where and how one copy of a mesh is drawn: scaled all over, then in Y, mirrored in X or not,
// then moved. `scale` keeps a thing's proportions -- it is how an item is fitted to a smaller
// slot when a tile holds more of them -- where `scale_y` deliberately does not, since a book's
// height varies from slot to slot but its width and depth do not.
struct Placement
{
    Vec3 offset;
    float scale = 1;
    float scale_y = 1;
    bool mirror_x = false;
    float dim = 0;        // 0 = full colour, 1 = the background (like the wireframe's mark mode)
    float depth_bias = 0; // pulls it this fraction nearer, so a decal on a surface wins (the marker)
};

// An opaque colour as ARGB, as the item pictures and the batch's pixels are kept.
inline uint32_t argb(SDL_Color c) { return 0xFF000000u | uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | uint32_t(c.b); }

// The same of a colour in floats (a material's, a lit sphere's), each part held to 0..1 and rounded
// to the nearest of 0..255. Not an overload of argb: a braced colour such as {150, 26, 26, 255}
// would then fit both.
inline uint32_t argb_of(SDL_FColor c)
{
    auto u = [](float v) { return uint32_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return 0xFF000000u | u(c.r) << 16 | u(c.g) << 8 | u(c.b);
}

// A depth-buffered rasteriser for the models. SDL's renderer draws triangles but keeps no depth,
// so sorting them far to near can go wrong where parts are close (a book and the board it stands
// on). This draws them itself, keeping each pixel's nearest depth, into an image that is then
// shown with one texture. Faces turned away from the camera are skipped; every face has one
// colour, lit from the eye and fading into the background with distance like the wireframe.
// The screen is cut into bands drawn by worker threads.
class MeshBatch
{
public:
    MeshBatch();
    ~MeshBatch();
    MeshBatch(const MeshBatch&) = delete;
    MeshBatch& operator=(const MeshBatch&) = delete;

    void begin(const Camera& cam, SDL_Color background, int width, int height);
    // As begin, but what is drawn is laid over what is on the screen already (the ground and sky of
    // your dimension): where nothing is drawn, the image is clear (IDEAS 19.207: one renderer for
    // every space).
    void begin_overlay(const Camera& cam, int width, int height);
    void add(const Mesh& mesh, const Placement& at);
    // One face, already placed in the world and coloured by its owner (who lights it as it likes):
    // clipped to the near plane, depth-tested at every pixel. Whether it faces the eye is the
    // owner's to say (a two-sided face is simply always given).
    void add_face(const Vec3 world[3], uint32_t argb);
    // The same painted with a texture: each corner's place on it, how many of its pixels a metre of the
    // face takes, and its light: each of red, green and blue times `mul` (0 to 1) plus `add` (0 to 1).
    void add_face_painted(const Vec3 world[3], const Texture& texture, const float uv[3][2], float texels, const float mul[3], const float add[3]);
    // A picture on a flat four-cornered face (corners top left, top right, bottom right, bottom
    // left as seen), its pixels read with perspective. Left out where any corner is behind the eye.
    // The picture must outlive draw().
    void add_picture(const Vec3 world[4], const sieve::RgbaImage& picture);
    // A model as the flat pane of it nearest the angle it is seen from (object_look.hpp), depth-tested at
    // each pixel by the surface it shows there. Its own axes and origin, as they stand in the world (the
    // axes any length, not necessarily square to one another), and its light: brightness is `ambient` and
    // `strength` times how squarely it faces `light`, coloured by `tint`, then `fog` of the way to `haze`.
    struct Standing
    {
        Vec3 origin, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
        Vec3 light{0, 1, 0};
        float ambient = 0.35f, strength = 0.65f, fog = 0;
        SDL_FColor tint{1, 1, 1, 1}, haze{0, 0, 0, 1};
    };
    // False, and nothing added, where the eye is in or right beside it: draw the model there.
    bool add_pane(PaneSet& panes, const Standing& at);
    // As add, but as a pane.
    bool add_as_pane(const Mesh& mesh, const Placement& at);
    // A line, drawn where nothing nearer covers it (a wireframe's edges over faces filled black).
    void add_edge(Vec3 a, Vec3 b, uint32_t argb);

    // Seen square-on instead (no perspective): what is given in camera space (x right, y up, z away
    // from the eye) lands at (centre_x + x * scale, centre_y - y * scale), nearer where z is smaller.
    // The Character Creator's and the setup menu's characters. Always laid over what is there, and
    // only the rectangle what was added reaches is drawn and uploaded (the rest is clear anyway).
    void begin_ortho(float centre_x, float centre_y, float scale, int width, int height);
    // A sphere drawn as a sphere: at each pixel the depth of its surface there, so spheres cut into
    // one another, into bones and into faces exactly where they meet (Edward, 14 November 2026: "render
    // them and have them interact with one another as true 3D but render to 2D"). Its look is one of
    // the characters' drawings: a flat disc, a disc lit from the upper left, a ring, or voxels (cells
    // of a grid fixed to the screen, each the sphere's depth at its centre, with a darker edge).
    struct SphereLook
    {
        enum class Style { Flat, Shaded, Ring, Voxels } style = Style::Flat;
        uint32_t argb = 0xFFFFFFFFu; // its colour fully lit
        float ambient = 0.25f;       // Shaded: the light where it faces away
        float cell = 4;              // Voxels: the cells' size on the screen, and the grid's origin
        float grid_x = 0, grid_y = 0;
        float min_radius = 0;        // on the screen, at least this many pixels (a far sphere still seen)
    };
    void add_sphere(Vec3 world_centre, float radius, const SphereLook& look);
    // The same in camera space (as the square-on characters give them), and a face and a line too.
    void add_sphere_cam(Vec3 centre, float radius, const SphereLook& look);
    void add_edge_cam(Vec3 a, Vec3 b, uint32_t argb);
    void add_face_cam(const Vec3 cam3[3], uint32_t argb);
    // A face whose colour runs smoothly between a colour at each corner (Gouraud's shading: each pixel's
    // red, green and blue taken across the face on the screen as its corners give them), for a surface
    // lit at its vertices rather than its faces (IDEAS 19.214's smooth drawing). Otherwise as add_face.
    void add_face_shaded(const Vec3 world[3], const uint32_t argb[3]);
    void add_face_shaded_cam(const Vec3 cam3[3], const uint32_t argb[3]);
    // Rasterises everything added and draws it over the whole render target.
    void draw(SDL_Renderer* r);
    size_t drawn() const { return drawn_; } // triangles in the last draw
    size_t panes_drawn() const { return panes_drawn_; }
    // Runs f(band, bands) for every band on the batch's threads (band 0 on this one) and returns when all are
    // done: for other per-frame pixel work between draws, such as the door portals' noise.
    void run_bands(const std::function<void(unsigned, unsigned)>& f);
    // The depth the last draw() left behind: 1 / camera depth for each pixel, row by row, larger
    // being nearer. Anything drawn over the models afterwards (the door portals) tests against
    // it so the models still hide what is behind them. Null before the first draw.
    const float* depth() const { return depth_.empty() ? nullptr : depth_.data(); }
    int width() const { return w_; }
    int height() const { return h_; }
    // Frees the texture; call before destroying the renderer.
    void release();

private:
    struct Tri
    {
        float x[3], y[3];  // screen position of each corner
        float A, B, C;     // 1 / camera depth over the screen: A x + B y + C (it is planar there)
        uint32_t colour;   // ARGB
        float ymin, ymax;
        const sieve::RgbaImage* picture = nullptr; // a picture's face: u/z and v/z planar too
        float Au = 0, Bu = 0, Cu = 0, Av = 0, Bv = 0, Cv = 0;
        bool shaded = false; // a colour a corner: red, green and blue each a plane over the screen
        float Ac[3] = {0, 0, 0}, Bc[3] = {0, 0, 0}, Cc[3] = {0, 0, 0};
        const Texture* texture = nullptr; // painted, its colour times mul plus add; foot over nearness is
        float mul[3] = {1, 1, 1}, add[3] = {0, 0, 0}, foot = 0; // how many of its pixels one of the screen's covers
    };
    struct PaneQuad
    {
        const Pane* pane;
        int x0, y0, x1, y1;     // the pixels it can reach
        float away;             // how far ahead its middle is
        // A pixel's ray, in the pane's frame (right, up, eye; the pane's cube 1 across the middle):
        // from the eye, `dir` = dx * x + dy * y + d0 for a camera depth of 1.
        Vec3 from, dx, dy, d0;
        Vec3 nx, ny, nz;        // the normal's own axes, as they turn it into the world
        Vec3 light;
        float ambient, strength;
        float tint[3], haze[3];
    };
    void raster_panes(int y0, int y1);
    std::vector<PaneQuad> panes_;
    size_t panes_drawn_ = 0;
    struct Edge
    {
        float x0, y0, x1, y1; // on the screen
        float n0, n1;         // 1 / camera depth at each end
        uint32_t colour;
    };
    struct Ball
    {
        float sx, sy, rs;   // its centre and radius on the screen
        float zc, r, k;     // its centre's depth and radius in camera space, and camera units a pixel
        SphereLook look;
    };
    struct Paint // a texture on a face, and its light
    {
        const Texture* texture;
        float uv[3][2];
        float mul[3], add[3], texels;
    };
    void push(const Vec3* cam3, uint32_t colour, float bias, const float (*uv)[2] = nullptr, const sieve::RgbaImage* picture = nullptr, const Vec3* rgb = nullptr,
              const Paint* paint = nullptr);
    // `rgb`, where given, is a colour a corner (red, green and blue from 0 to 255), cut with the corners.
    void clip_push(const Vec3* cam3, uint32_t colour, float bias, const Vec3* rgb = nullptr, const Paint* paint = nullptr);
    // Where a camera-space point lands, and its nearness (larger nearer: 1 / depth with perspective,
    // a large number less the depth square-on; either is planar on the screen).
    Point2 project(Vec3 c) const;
    float nearness(float z) const { return ortho_ ? kOrthoFar - z : 1.0f / z; }
    float near_limit() const { return ortho_ ? -1e30f : cam_->near_z; }
    void raster_balls(int y0, int y1);
    static constexpr float kOrthoFar = 1e6f;
    std::vector<Edge> edges_;
    std::vector<Ball> balls_;
    bool overlay_ = false, ortho_ = false;
    float ocx_ = 0, ocy_ = 0, oscale_ = 1;
    void raster_band(int y0, int y1);

    const Camera* cam_ = nullptr;
    SDL_FColor bg_{};
    uint32_t bg_argb_ = 0xFF000000u;
    int w_ = 1, h_ = 1;
    std::vector<Tri> tris_;
    std::vector<uint32_t> colour_; // the image the bands draw into, uploaded in one go
    uint32_t* pixels_ = nullptr;   // colour_.data() while the bands are running
    int pitch_ = 0;                // pixels per row there
    // The rectangle of the target drawn, in its own pixels: the whole of it, but square-on only what
    // everything added reaches (draw(), OPTIMISATIONS 3). colour_ and depth_ hold that rectangle's
    // pixels; every coordinate stays the target's, so each comparison is the same as drawing it whole.
    int ox_ = 0, oy_ = 0, rw_ = 1, rh_ = 1;
    // What the texture holds outside the rectangle must be clear, as the whole picture was: it is
    // cleared once when made, and the part of the last rectangle drawn that the next does not cover
    // is cleared then (the texture is always shown whole, so the window's scaling maps it as before).
    SDL_Rect last_{0, 0, 0, 0};
    bool tex_clear_ = false;
    std::vector<uint32_t> zeros_;
    std::vector<float> depth_;
    SDL_Texture* texture_ = nullptr;
    SDL_Renderer* texture_owner_ = nullptr;
    int tex_w_ = 0, tex_h_ = 0;
    size_t drawn_ = 0;
    struct Pool;
    std::unique_ptr<Pool> pool_;
};

} // namespace hallway
