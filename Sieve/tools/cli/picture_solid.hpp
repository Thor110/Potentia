// Sieve CLI — from a picture to a solid and a scene (IDEAS §19.311, SPECIFICATIONS §12.0v): what
// `sieve solid` does with one picture, apart from its files. The two depth models (the near side's and
// the far side's) give what the picture cannot say; sieve/views.hpp does the rest.
#pragma once

#include "cli/depth_run.hpp"
#include "sieve/image.hpp"
#include "sieve/views.hpp"

#include <cstdint>
#include <istream>
#include <string>
#include <vector>

namespace sieve::cli {

struct SolidPlan
{
    uint32_t side = 96;     // the picture is read at this many cells a side
    uint32_t grid = 64;     // and the solid made on this grid
    uint32_t smooth = 2;    // rounds of smoothing
    bool blocks = false;    // cubes instead
    bool scene = false;     // the ground and the wall behind it too
    bool square = false;    // leave its edges as thick as the models give, not rounded to its outline
    bool keep_light = false; // leave the picture's own light on it
};
struct PictureSolid
{
    views::Solid solid;
    views::View near_side, far_side;   // of the thing alone, filling its square
    std::vector<uint32_t> depth_near, depth_far; // what the models gave, 10 by 10
    views::Light light;                // the light found
};

// A picture fitted into a square of `side`, its own shape kept, what is outside it clear; averaged.
RgbaImage squared(const RgbaImage& img, uint32_t side);
// The thing in a picture, by its background: whatever cannot be reached from the edge by small steps
// of colour that stay near the colour they began from. Empty where that gives nothing sensible (under
// 2% or over 85% of the picture). A clear pixel is background. `holes`: where the edge
// is all of about one colour, what is that colour inside the thing is background too (a cup's handle).
std::vector<uint8_t> cut_out(const RgbaImage& square, bool holes = false);
// Throws std::invalid_argument where the thing cannot be cut out.
PictureSolid solid_of_picture(const RgbaImage& picture, const DepthModel& near_model, const DepthModel& far_model, const SolidPlan& plan);

// A model as triangles in views-v1's cube, its middle at the middle, turned any way within it: an .obj
// with its material colours (`mtl_text` gives the text of a library it names).
views::Solid solid_of_obj(std::istream& in, const std::function<std::string(const std::string&)>& mtl_text);
// The solid lit from the eye, as the hallway lights its models, on `ground`; twice as fine and
// averaged down.
RgbaImage shown(const views::Solid& s, uint32_t side, views::Angle angle, uint32_t ground = 0);

// A depth as a grey of 1 to 255 (nearest brightest), 0 where there is nothing, and back.
uint8_t depth_to_grey(int32_t d);
int32_t grey_to_depth(uint8_t g);

} // namespace sieve::cli
