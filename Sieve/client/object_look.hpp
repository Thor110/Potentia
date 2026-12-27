// Sieve hallway — how things are drawn when Wireframe is off (IDEAS §19.312): the detail they are
// loaded at, and as what. The same for every space: the hallway's shelves and your dimension's objects.
//
//   Detail   medium: the models in the meshes folder. Or a pack: a folder of packs/ beside the programs
//            whose meshes replace those of the same name, with textures; what it lacks stays medium.
//   Drawing  models; models with panes far off; voxels; or panes everywhere.
//
// A pane is a flat picture of a model seen from a few fixed angles, each cell with its depth, colour and
// the way its surface faces (sieve/views.hpp makes them). Drawn, the view nearest the eye's own angle is
// stood in the model's place, and each pixel looks into it for the surface it would meet, so it turns,
// is lit, and hides and is hidden as the model is, at a cost that is its size on the screen, however
// many triangles the model has. The voxels are the same views made into cubes, joined as the characters'
// voxels are.
#pragma once

#include "camera.hpp"
#include "sieve/views.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace hallway {

struct Mesh;

enum ObjectDrawing : int { kObjectModels = 0, kObjectPanesFar = 1, kObjectVoxels = 2, kObjectPanes = 3 };
inline constexpr int kObjectDrawings = 4;

// The choice, one for the program ([graphics] objects and detail, set as view_rooms is). A change of
// detail makes object_detail_version() differ, so what holds loaded models loads them again.
void set_object_look(int drawing, const std::string& detail);
int object_drawing();
const std::string& object_detail();
uint32_t object_detail_version();
// The packs there are: "medium", then each folder of packs/ that holds a pack.ini, by name.
std::vector<std::string> object_details();

inline constexpr uint32_t kPaneSide = 96;  // a pane's cells each way
inline constexpr uint32_t kBlockGrid = 24; // the voxels' cells along a model's longest way

struct PaneCell
{
    float lift = -2; // towards the pane's eye, of the model's radius; below -1.5 nothing
    uint32_t rgb = 0;
    float n[3] = {0, 0, 0}; // the surface's normal, in the model's own axes
};
struct Pane
{
    std::array<float, 3> right{}, up{}, eye{}; // unit directions, in the model's own axes
    std::vector<PaneCell> cells;               // kPaneSide each way, from the top left
    std::array<float, 3> lo{1, 1, 1}, hi{-1, -1, -1}; // the box what it holds fills: right, up, eye
};
// A model's panes, each made the first time it is asked for, and kept.
class PaneSet
{
public:
    explicit PaneSet(const Mesh& m);
    // The pane whose eye is nearest this direction from the model's middle (its own axes).
    const Pane& towards(Vec3 direction);
    Vec3 middle() const { return middle_; }
    float radius() const { return radius_; }
    size_t made() const { return panes_.size(); }

private:
    const Mesh* mesh_; // (the mesh that holds this)
    Vec3 middle_;
    float radius_ = 1;
    sieve::views::Solid solid_;
    std::map<std::pair<int, int>, Pane> panes_;
};

// A mesh's panes and voxels, made when first drawn. Never copied with it: a copy is about to be changed.
struct MeshLooks
{
    std::shared_ptr<PaneSet> panes;
    std::shared_ptr<const Mesh> blocks;
    MeshLooks() = default;
    MeshLooks(const MeshLooks&) {}
    MeshLooks& operator=(const MeshLooks&) { return *this; }
};
PaneSet& panes_of(const Mesh& m);
const Mesh& blocks_of(const Mesh& m); // (the mesh itself where nothing could be made of it)
// Whether a model `radius` across at `depth` from the eye is small enough on the screen to be a pane
// (kObjectPanesFar): no more than half as many pixels across as a pane has cells.
bool pane_far(float radius, float depth, float focal);

} // namespace hallway
