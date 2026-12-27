// Sieve — views-v1: a thing as pictures of it, and a solid from such pictures (IDEAS §19.311,
// SPECIFICATIONS §12.0v). The one place where a model becomes flat pictures with a depth at each cell
// (what the hallway's panes are drawn from) and where pictures from known angles become a closed
// model again (photogrammetry, the angles given rather than worked out).
//
//   - Everything sits in a cube from -kOne to kOne each way, x right, y up, z towards the eye at
//     angle (0, 0). A view is square-on (no perspective): `side` by `side` cells over that square.
//   - An angle is whole steps of 15 degrees: `turn` (0 .. 23) about y, the eye going from +z towards
//     +x, and `rise` (-6 .. 6), the eye going up.
//   - A cell's depth is how far towards the eye its surface is, -kOne to kOne; kNone where nothing is
//     there; kUnknown where something is, but not how near (an outline).
//   - Whole numbers only, so the same pictures give the same solid on every machine.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace sieve::views {

inline constexpr const char* kViewsVersion = "views-v1";
inline constexpr int32_t kOne = 1 << 14;
inline constexpr int32_t kNone = INT32_MIN, kUnknown = INT32_MIN + 1;
inline constexpr uint32_t kMostSide = 256, kMostGrid = 128;

using Point = std::array<int32_t, 3>;

struct Angle
{
    int32_t turn = 0, rise = 0;
    bool operator==(const Angle&) const = default;
};
// The angle's three directions, each kOne long: the view's right, its up, and towards the eye.
struct Frame
{
    std::array<int64_t, 3> right, up, eye;
};
Frame frame_of(Angle a);

struct View
{
    uint32_t side = 0;
    Angle angle;
    std::vector<int32_t> depth;   // side * side, row after row from the top
    std::vector<uint32_t> rgb;    // 0xRRGGBB
    std::vector<uint32_t> face;   // capture's: the face seen there, from 1; 0 none (else empty)
    void check() const; // throws std::invalid_argument
};

struct Face
{
    uint32_t a = 0, b = 0, c = 0; // anticlockwise seen from outside
    uint32_t rgb = 0xC0C0C0;
};
struct Solid
{
    std::vector<Point> points;
    std::vector<Face> faces;
};

// The solid seen from an angle: at each cell the nearest face over its middle (the first given on a
// tie), whichever way it faces. A corner may lie up to twice kOne out; what falls outside is cut off.
View capture(const Solid& s, uint32_t side, Angle angle);

// Pictures to a solid. The cube is cut into grid^3 cells. A cell's middle is outside where any view
// sees nothing over it, or sees past it to surfaces (there and at the four cells beside) all more than
// three cells behind; near a surface it takes the mean of how far each view says it is in front of or
// behind it, of the views that do not graze it (those five depths within three cells of one another);
// behind every surface it is inside. `smooth` rounds of averaging over neighbours follow, then the
// surface, closed, where the field changes sign (surface nets); each face takes its colour from the view
// it faces most.
Solid rebuild(std::span<const View> views, uint32_t grid, uint32_t smooth = 0);
// The same solid as cubes, their faces joined where they share a plane and a colour
// (sieve::join_voxel_faces, the characters' own).
Solid rebuild_blocks(std::span<const View> views, uint32_t grid);
// Cubes on a grid across the cube, x quickest and then y: `filled` says which cells are there, `colour`
// gives a cell's own towards one of kVoxelDirs' six ways. Only the faces between a filled cell and an
// empty one are made, joined as above.
Solid cubes(uint32_t grid, std::span<const uint8_t> filled, const std::function<uint32_t(uint32_t cell, uint8_t dir)>& colour);

// A depth of grey16 (0 nothing, 1 farthest .. 15 nearest; w by h cells) as a view of `side`: between
// the cells that hold something the depth runs smoothly. With `mask` (side * side, not 0: something
// there), the outline is the mask's; without it, the cells' own. `far` says the depth is of the far
// side as seen from the front (IDEAS 19.311's second model): the view is then from behind, turn 12.
View view_of_depth(std::span<const uint32_t> depth, uint32_t w, uint32_t h, uint32_t side, std::span<const uint32_t> rgb,
                   std::span<const uint8_t> mask = {}, bool far = false);
// The near and the far side made to agree: where the far side would be nearer than the near one, both
// are set to the middle of the two. `back` is turn 12 of `front`'s angle.
void part(View& front, View& back);
// The two sides brought together towards their outline, as a round thing's are: nowhere further from the
// middle of the two than the surface of the widest ball that fits the outline there (a disc within the
// outline, holding the cell: of those round the cells none of whose eight neighbours is further in, or
// the cell's own). A side already nearer is left as it is.
void round_off(View& front, View& back);

// The light a picture seems to be lit by, given its depth: of the lights from every angle in front,
// the one whose shading over the depth's slopes goes best with the picture's brightness, and how much
// of the brightness is there without it. `strength` 0: none found (flat, or no slope).
struct Light
{
    Angle from;
    int32_t ambient = 256, strength = 0; // brightness is ambient + strength * cosine, in 1/256
};
Light find_light(const View& v);
// The picture as it would be with its light taken off (`was`) and another put on (`now`).
std::vector<uint32_t> relight(const View& v, const Light& was, const Light& now);

// Wavefront text, and the material library it names: a material for each colour, kept to 32 levels of
// red, green and blue. Units: kOne is 1.
std::string obj_of(const Solid& s, const std::string& mtl_name, const std::string& note);
std::string mtl_of(const Solid& s);
// The number of edges not shared by two faces that run along it opposite ways: 0 for a closed solid.
size_t open_edges(const Solid& s);

} // namespace sieve::views
