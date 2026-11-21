# Changes

One commit on top of b1d1ad4 (review 5's fixes): the door portals' lag.

## What you should notice
- With full graphics (Wireframe off, door portals on), turning to face a door, or walking up to one, should no longer
  stall the frame. Every door's noise is now drawn into one window-sized picture, uploaded once a frame, and worked
  out on several threads. The texture behind it is made once (again only if the window changes size) rather than
  each time a door looked bigger than any before, and the renderer no longer waits once for every door in view.
- The portals look exactly as before.
- `hallway --timings` now shows `hallway.portal`.

Please tell me whether the spikes are gone on your machine: here the renderer is software only, so the GPU side
could not be measured.

## Files to delete by hand
None.
