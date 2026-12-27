// Sieve hallway -- how the windows, boxes and buttons are drawn: the UI's style (IDEAS 19.314). A style is
// a small text file in data/styles (styles/ beside the programs), so anyone can make one with a text editor:
//
//   [style]
//   name = Round
//   corner = round        square, cut or round
//   radius = 10           how much of a corner is cut or rounded, in pixels (0 to 40)
//   line = 2              how thick a frame is, in pixels (1 to 6)
//   fill = 100            how strongly boxes and buttons are filled, in percent (0 to 300)
//   ink = #40FF90         the frames and headings (left out: each line's own colour)
//   text = #FFFFFF        the words
//   quiet = #969696       the notes and keys
//   ground = #001408      behind the words of a window (left out: each line's own colour)
//
// Potentia Settings > Graphics > UI Style ([graphics] ui_style). `classic` is how Sieve has always been
// drawn, needs no file, and stays the default. The chosen file is read again within a second of being
// saved, so a style can be tried while it is written.
#pragma once

#include "dimensions.hpp"

#include <SDL3/SDL.h>
#include <optional>
#include <string>
#include <vector>

namespace hallway {

struct UiStyle
{
    enum class Corner { Square, Cut, Round } corner = Corner::Square;
    std::string title = "Classic";
    int radius = 0, line = 1, fill = 100;
    std::optional<SDL_Color> ink, text, quiet, ground;
    // A style file's text; what it does not say, or says wrongly, stays as classic has it.
    static UiStyle parse(const std::string& text);
};

void set_ui_style(const std::string& name); // "classic", or a file's name in the styles folder
const std::string& ui_style_name();
const UiStyle& ui_style();
std::vector<std::string> ui_styles(); // every style there is, classic first
void ui_style_poll();                 // once a frame: the file read again where it has changed

// A box filled, and its frame, in the renderer's draw colour, as the style has corners and lines.
void ui_fill(SDL_Renderer* r, const SDL_FRect* box);
void ui_frame(SDL_Renderer* r, const SDL_FRect* box);

// The colours words and frames are drawn in: the style's, or else those given.
SDL_Color ui_ink(const Theme& th);
SDL_Color ui_ink(SDL_Color own); // the style's, or else this
SDL_Color ui_edge(const Theme& th);   // a window's frame and headings on its ground (the line's edge colour)
SDL_Color ui_ground(const Theme& th); // a window's ground
SDL_Color ui_text();
SDL_Color ui_quiet();

} // namespace hallway
